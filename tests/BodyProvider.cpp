// SPDX-License-Identifier: GPL-3.0-or-later
// The actual interface map, BodyMorph provider, keyed storage and co-save
// codec live in this DLL. Actor and mesh tokens are never dereferenced.
#include "orm/NativeAPI.h"
#include <utility>
#include <algorithm>
#include "DebugReports.h"
#include <memory>

namespace {
using Ref=RE::TESObjectREFR;
using Callback=IBodyMorphInterface::MorphShapeCallback;
struct Runtime final : orm::BodyRuntime {
    bool morphsEnabled() const noexcept override {return true;}
    std::uint32_t id(Ref* ref) const noexcept override
    {return static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(ref));}
    Ref* find(std::uint32_t value) override {return reinterpret_cast<Ref*>(std::uintptr_t{value});}
    std::uint64_t world() const noexcept override {return 0;}
    void withReference(Ref*,const std::function<void()>& visit) override {visit();}
    bool current(Ref* actor,std::uint32_t form) const noexcept override {return actor && id(actor)==form;}
    void apply(Ref*,bool immediate) override {jobs+=immediate ? 10 : 1;}
    void weight(Ref*,bool immediate) override {jobs+=immediate ? 1000 : 100;}
    void vertices(Ref* actor,RE::NiAVObject* root,bool attached) override
    {
        visits+=attached ? 10 : 1;
        if (hook && attached) hook(actor,root,nullptr,nullptr,nullptr);
    }
    void limit(std::uint64_t bytes) override {budget=bytes;}
    std::uint64_t clearCache() override {return std::exchange(budget,0);}
    std::vector<std::string> names() override {return {"Hips","hips","FixtureWithNonInlineStorage"};}
    void callback(Callback cb,std::uint64_t order) override {hook=cb;priority=order;}
    std::uint32_t evaluate(Ref* actor) override {return id(actor)==0x14 ? 43 : 0;}
    void failed(const char*) noexcept override {++errors;}

    std::uint64_t budget{},priority{};
    Callback hook{};
    std::uint32_t jobs{},visits{},errors{};
} runtime;
obm::Store values;
orm::BodyMorphAPI provider(values,runtime);
orm::Interfaces services;
obm::Bytes saved,names;
}

extern "C" __declspec(dllexport) bool bodyExchange(std::uint32_t type,void* data,std::uint32_t length)
{
    static const bool once=[] {
        test_support::stderrReports();
        services.provide("BodyMorph",provider);
        return true;
    }();
    return once && services.exchange(type,data,length);
}

extern "C" __declspec(dllexport) bool bodyLayout(void* observer,std::size_t text)
{
    return observer==static_cast<IAddonAttachmentInterface*>(&provider) && text==sizeof(orm::interop::FixedString);
}

extern "C" __declspec(dllexport) bool bodyDispatch(std::uint32_t rounds,std::uint64_t priority)
{
    return !runtime.errors && runtime.jobs==rounds*1111 && runtime.visits==rounds*11 &&
        runtime.priority==priority;
}

extern "C" __declspec(dllexport) bool bodyImport(const std::uint8_t* data,std::size_t length,
    const std::uint8_t* cleared,std::size_t clearedLength)
try {
    if (!data || !length || length>obm::Limits::fileBytes) return false;
    std::vector<obm::EmptyName> rows;
    if (clearedLength) {
        if (!cleared || clearedLength>obm::Limits::fileBytes) return false;
        rows=obm::decodeEmptyNames({cleared,clearedLength});
    }
    values.replace(obm::decodeState({data,length}),rows);
    return true;
} catch (...) {return false;}

extern "C" __declspec(dllexport) bool bodyMatches(const std::uint8_t* data,std::size_t length,
    const std::uint8_t* cleared,std::size_t clearedLength)
{
    return saved.size()==length && std::equal(saved.begin(),saved.end(),data) &&
        (clearedLength ? names.size()==clearedLength && std::equal(names.begin(),names.end(),cleared)
                       : names==obm::Bytes(4));
}

extern "C" __declspec(dllexport) bool bodyCheckpoint(bool load)
try {
    if (load) values.replace(obm::decodeState(saved),obm::decodeEmptyNames(names));
    else {
        std::vector<obm::EmptyName> registration;
        saved=obm::encodeState(values.entries(&registration));
        names=obm::encodeEmptyNames(registration);
    }
    return true;
} catch (...) {return false;}

#if defined(_DEBUG) && !defined(_DLL)
// Test-only helper. With separate static debug heaps the module that
// constructed the returned vector must destroy its elements and storage.
extern "C" __declspec(dllexport) void bodyReleaseNames(std::vector<orm::interop::FixedString>* namesInCaller)
{
    std::destroy_at(namesInCaller);
}
#endif
