// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/AttachmentJobs.h"
#include "orm/Face.h"
#include <array>

namespace orm::attachments {

// The Papyrus stack number alone is insufficient after a load. Both
// registries must refer to the same waiting stack. The caller holds
// runningStacksLock for the entire lifetime of the borrowed frame.
namespace detail {
template<class VM>
auto lockedFrame(VM& vm,std::uint32_t id) -> decltype(vm.waitingLatentReturns.begin()->second->top)
{
    const auto waiting=vm.waitingLatentReturns.find(id);
    if (waiting==vm.waitingLatentReturns.end() || !waiting->second) return nullptr;
    const auto running=vm.allRunningStacks.find(id);
    const auto* stack=waiting->second.get();
    if (running==vm.allRunningStacks.end() || running->second.get()!=stack ||
        stack->stackID!=id || !stack->frames || !stack->top || stack->top->parent!=stack) return nullptr;
    return stack->top;
}

template<class VM,class Frame>
Invocation identify(VM& vm,Frame* frame)
{
    if (!frame || !frame->owningFunction) return {};
    return {reinterpret_cast<std::uintptr_t>(&vm),reinterpret_cast<std::uintptr_t>(frame->parent),
        reinterpret_cast<std::uintptr_t>(frame),reinterpret_cast<std::uintptr_t>(frame->owningFunction.get())};
}
} // namespace detail

// Keep a strong reference to the function and release the VM lock before
// virtual calls, handle resolution, logging or scene work.
template<class Guard,class VM>
auto waitingFunction(VM& vm,std::uint32_t id,Invocation* captured=nullptr)
{
    using Function=decltype(vm.waitingLatentReturns.begin()->second->top->owningFunction);
    Guard lock(vm.runningStacksLock);
    const auto* frame=detail::lockedFrame(vm,id);
    if (captured) *captured=detail::identify(vm,frame);
    return frame ? frame->owningFunction : Function{};
}

inline bool samePapyrusName(std::string_view actual,std::string_view expected) noexcept
{
    if (actual.size()!=expected.size()) return false;
    const auto fold=[](char c) {return c>='A' && c<='Z' ? static_cast<char>(c+('a'-'A')) : c;};
    for (std::size_t i=0;i<actual.size();++i)
        if (fold(actual[i])!=fold(expected[i])) return false;
    return true;
}

template<class Function>
bool meshFunction(const Function& function,bool detach)
{
    return function && function->GetIsNative() && function->GetIsStatic() &&
        samePapyrusName(function->GetObjectTypeName().c_str(),"nioverride") &&
        samePapyrusName(function->GetName().c_str(),detach ? "detachmesh" : "attachmesh") &&
        function->GetParamCount()==(detach ? 3U : 6U);
}

template<class Guard,class VM>
Status waitingForMesh(VM* vm,std::uint32_t id,bool detach,Invocation* expected=nullptr)
{
    if (!vm) return Status::waitingForVM;
    Invocation current;
    const auto function=waitingFunction<Guard>(*vm,id,&current);
    if (!function) return Status::notSuspended;
    if (!meshFunction(function,detach)) return Status::wrongFunction;
    if (expected && *expected && *expected!=current) return Status::wrongRequest;
    // Function metadata is virtual. It can invalidate a previously
    // matching stack before the first argument is even read.
    Guard lock(vm->runningStacksLock);
    if (detail::identify(*vm,detail::lockedFrame(*vm,id))!=current) return Status::wrongRequest;
    if (expected) *expected=current;
    return Status::ready;
}

// Ask the current VM for its own typed slots. No saved address participates
// in locating the frame, its variables or the actor.
template<class Guard,class VM,class Variable>
bool copyArguments(VM& vm,std::uint32_t id,bool detach,std::array<Variable,6>& args,
    const Invocation* expected=nullptr)
{
    const auto function=waitingFunction<Guard>(vm,id);
    if (!meshFunction(function,detach)) return false;
    const unsigned count=detach ? 3U : 6U;
    Guard lock(vm.runningStacksLock);
    auto* frame=detail::lockedFrame(vm,id);
    if (!frame || frame->owningFunction.get()!=function.get() || frame->size<count ||
        (expected && *expected!=detail::identify(vm,frame))) return false;
    const auto& pages=frame->parent->pages;
    for (std::uint32_t page=0;page<pages.size();++page) {
        const auto& entry=pages[page];
        if (!entry.page || !entry.page->IsInRange(frame)) continue;
        for (unsigned i=0;i<count;++i) args[i]=frame->GetStackFrameVariable(i,page);
        return true;
    }
    return false;
}

// A stack ID and function can both be reused. Where the VM exposes
// argument slots, reject a different call even if the method still
// matches. The filter array can be edited through another Papyrus
// reference while suspended. Never replace the submitted snapshot.
template<class Guard,class Reference,class Variable,class VM>
Status waitingForRequest(VM* vm,const Request& job,Invocation* expected=nullptr)
{
    if (!vm) return Status::waitingForVM;
    Invocation local;
    auto* wait=expected ? expected : &local;
    const auto initial=waitingForMesh<Guard>(vm,job.stack,job.remove,wait);
    if (initial!=Status::ready) return initial;
    std::array<Variable,6> args{};
    if (!copyArguments<Guard>(*vm,job.stack,job.remove,args,wait))
        return waitingForMesh<Guard>(vm,job.stack,job.remove,wait);
    // Handle resolution may call VM code. Do it after releasing the
    // stack lock and recheck the waiting function before returning.
    if (args[0].IsObject()) {
        auto* ref=args[0].template Unpack<Reference*>();
        if (ref && ref->GetFormID()!=job.ref) return Status::wrongRequest;
    }
    if (args[1].IsBool() && args[1].GetBool()!=job.first) return Status::wrongRequest;
    const auto& name=args[job.remove ? 2 : 3];
    if (name.IsString() && !samePapyrusName(name.GetString(),job.name)) return Status::wrongRequest;
    if (!job.remove) {
        if (args[2].IsString()) {
            const auto path=args[2].GetString();
            if (path.size()>1024 || face::pathKey(path)!=face::pathKey(job.path)) return Status::wrongRequest;
        }
        if (args[4].IsBool() && args[4].GetBool()!=job.replace) return Status::wrongRequest;
    }
    return waitingForMesh<Guard>(vm,job.stack,job.remove,wait);
}

template<class Reference,class Variable>
std::optional<Request> decodeArguments(const std::array<Variable,6>& args,std::uint32_t stack,bool detach)
{
    if (!args[0].IsObject() || !args[1].IsBool() || !args[2].IsString()) return {};
    auto* ref=args[0].template Unpack<Reference*>();
    if (!ref || ref->IsDeleted() || !ref->GetFormID()) return {};
    Request job{stack,ref->GetFormID(),args[1].GetBool(),detach,false,{},{},{}};
    if (detach) {
        if (args[2].GetString().size()>255) return {};
        job.name=args[2].GetString();
    } else {
        if (!args[3].IsString() || !args[4].IsBool() || args[2].GetString().size()>1024 ||
            args[3].GetString().size()>255) return {};
        job.path=args[2].GetString();
        job.name=args[3].GetString();
        job.replace=args[4].GetBool();
        const auto type=args[5].GetType().GetRawType();
        using Raw=decltype(args[5].GetType().GetRawType());
        if (type==Raw::kStringArray) {
            if (auto list=args[5].GetArray()) {
                if (list->size()>128) return {};
                for (const auto& entry:*list) {
                    if (!entry.IsString() || entry.GetString().size()>255) return {};
                    job.filter.emplace_back(entry.GetString());
                }
            }
        } else if (type!=Raw::kNone && type!=Raw::kNoneArray) return {};
    }
    if (!job.valid()) return {};
    return job;
}

} // namespace orm::attachments
