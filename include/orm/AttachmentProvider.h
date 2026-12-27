// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Text.h"
#include "orm/interop/IPluginInterface.h"

#include <cstring>
#include <mutex>
#include <set>
#include <stdexcept>
#include <utility>

namespace orm::attachments {

// Scene retains the selected reference, view, anchor, holder and groups
// through synchronous engine calls. The queue gets only IDs and a stamp.
// No engine call or third-party callback runs under the membership lock.
template<class Scene>
class Provider final : public IAttachmentInterface {
    using Ref=RE::TESObjectREFR*;
    using Object=RE::NiAVObject;
    using ID=std::uint32_t;
    using Target=std::pair<ID,bool>;
    using Owners=std::set<Target>;
public:
    skee_u32 GetVersion() override {return 1;}
    bool tracks(ID id) const
    {
        std::scoped_lock guard(lock_);
        return owners_.contains({id,false}) || owners_.contains({id,true});
    }
    void forget(ID id)
    {
        std::scoped_lock guard(lock_);
        for (bool first:{false,true}) owners_.erase({id,first});
    }
    void abandonWorld()
    {
        std::scoped_lock guard(lock_);
        advance();
        owners_.clear();
    }
    void Revert() override
    try {
        const auto world=Scene::world();
        ID prior{};
        Owners targets;
        {
            std::scoped_lock guard(lock_);
            prior=advance();
            targets.swap(owners_);
        }
        if (targets.empty()) return;
        auto detach=[targets=std::move(targets),world,prior] {
            if (!Scene::mainThread()) return;
            for (const auto& [id,first]:targets) {
                if (world!=Scene::world()) return;
                try {
                    Scene view(Scene::find(id),first,false);
                    if (!view.live() || view.id!=id) continue;
                    // A replacement installed since Revert belongs to
                    // another stamp even in the same world and holder.
                    for (const auto& group:view.marked(prior)) {
                        if (world!=Scene::world() || !view.live()) break;
                        if (Scene::stamp(group.get())==prior) view.remove(group.get());
                    }
                    if (world==Scene::world() && view.live()) view.prune();
                } catch (...) {Scene::failure("revert",id);}
            }
        };
        if (Scene::mainThread()) detach();
        else Scene::defer(std::move(detach));
    } catch (...) {Scene::failure("dispatch",0);}

    bool AttachMesh(Ref ref,const char* path,const char* name,bool first,bool replace,
                    const char** filter,skee_u32 count,Object*& out,char* error,skee_u64 length) override
    try {
        out=nullptr;
        if (error && length) error[0]='\0';
        if (!Scene::mainThread()) throw std::runtime_error("Mesh attachment requires the game thread");
        if (!ref || !bounded(name,255) || !*name || !bounded(path,1024) || !*path ||
            count>4096 || (count && !filter)) throw std::runtime_error("Invalid mesh attachment parameters");
        const auto world=Scene::world();
        const auto mark=current();
        const std::string key{name};
        Scene view(ref,first,true);
        if (!view.id || !view.available()) throw std::runtime_error("Unavailable attachment skeleton");
        auto previous=view.named(key.c_str());
        const auto original=previous ? Scene::stamp(previous.get()) : 0;
        if (previous && !replace && (!original || original==mark)) {
            if (!view.live() || world!=Scene::world() || current()!=mark)
                throw std::runtime_error("Attachment changed during lookup");
            out=previous.get();
            return true;
        }
        std::set<std::string> omit;
        for (std::uint32_t i=0;i<count;++i) {
            if (!filter[i]) continue;
            if (!bounded(filter[i],1024)) throw std::runtime_error("Invalid mesh filter");
            omit.insert(lower(filter[i]));
        }
        auto group=view.prepare(path,key.c_str(),omit,mark);
        if (!group || Scene::stamp(group.get())!=mark || world!=Scene::world() ||
            !view.available() || view.named(key.c_str()).get()!=previous.get())
            throw std::runtime_error("Attachment target changed during preparation");
        const Target target{view.id,first};
        {
            std::scoped_lock guard(lock_);
            if (mark!=stamp_) throw std::runtime_error("Attachment cancelled during preparation");
            owners_.insert(target);
        }
        bool installed{};
        const auto live=[&] {
            return world==Scene::world() && current()==mark && view.live();
        };
        const auto check=[&] {
            if (!live() || view.named(key.c_str()).get()!=group.get())
                throw std::runtime_error("Attachment changed during activation");
        };
        try {
            view.link();
            if (!live() || view.named(key.c_str()).get()!=previous.get())
                throw std::runtime_error("Attachment holder changed");
            if (previous && !view.remove(previous.get()))
                throw std::runtime_error("Previous attachment is still present");
            if (!live() || view.named(key.c_str()) || !view.insert(group.get()))
                throw std::runtime_error("Cannot publish mesh attachment");
            installed=true;
            check();
            view.update(group.get());
            check();
            view.morph(group.get());
            check();
            view.apply(group.get());
            check();
            out=group.get();
            return true;
        } catch (...) {
            // Roll back only our own failed activation. A nested detach,
            // replacement or world change is authoritative.
            if (live()) {
                auto occupant=view.named(key.c_str());
                const bool ours=occupant.get()==group.get();
                if (ours) view.remove(group.get());
                if ((ours || !installed) && previous && (!original || original==mark) &&
                    live() && !view.named(key.c_str()) && !view.insert(previous.get()))
                    Scene::failure("restore",view.id);
                if (live()) {
                    releaseEmpty(view,target,mark);
                    view.prune();
                }
            } else if (world==Scene::world() && current()==mark && !view.hasHolder()) {
                removeTarget(target,mark);
            }
            throw;
        }
    } catch (const std::exception& ex) {
        message(error,length,ex.what());
        return false;
    } catch (...) {
        message(error,length,"Unexpected mesh attachment failure");
        return false;
    }

    bool DetachMesh(Ref ref,const char* name,bool first) override
    try {
        if (!Scene::mainThread() || !ref || !bounded(name,255) || !*name) return false;
        Scene view(ref,first,false);
        if (!view.live()) return false;
        auto old=view.named(name);
        if (!old || !view.remove(old.get())) return false;
        if (view.live()) {
            releaseEmpty(view,{view.id,first},current());
            view.prune();
        }
        Scene::refresh(view.id);
        return true;
    } catch (...) {Scene::failure("detach",0);return false;}

private:
    static bool bounded(const char* value,std::size_t max)
    {
        if (!value) return false;
        for (std::size_t i=0;i<=max;++i) if (!value[i]) return true;
        return false;
    }
    static void message(char* dest,skee_u64 bytes,const char* text) noexcept
    {
        if (!dest || !bytes) return;
        const auto n=static_cast<std::size_t>(std::min<skee_u64>(bytes-1,std::strlen(text)));
        std::memcpy(dest,text,n);
        dest[n]='\0';
    }
    ID current() const
    {
        std::scoped_lock guard(lock_);
        return stamp_;
    }
    ID advance()
    {
        const ID old=stamp_;
        if (!++stamp_) ++stamp_;
        return old;
    }
    void removeTarget(Target target,ID mark)
    {
        std::scoped_lock guard(lock_);
        if (mark==stamp_) owners_.erase(target);
    }
    void releaseEmpty(const Scene& view,Target target,ID mark)
    {
        if (!view.containsMark(mark)) removeTarget(target,mark);
    }

    mutable std::mutex lock_;
    ID stamp_{1};
    Owners owners_;
};

} // namespace orm::attachments
