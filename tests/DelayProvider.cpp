// SPDX-License-Identifier: GPL-3.0-or-later
#include "interop/DelayWire.h"
#include "orm/interop/LegacyObjects.h"

namespace {
using namespace orm::attachments;
using namespace orm::attachments::legacy;
struct Adapter {
    struct Source final : Input {
        SKSESerializationInterface* io;
        explicit Source(SKSESerializationInterface* in):io(in) {}
        bool read(void* out,std::uint32_t count) override {return io->read(out,count);}
        std::uint32_t resolve(std::uint32_t saved) override {
            return saved==0x03000123 || saved==0xFE123FED ? 0xFE123FED : 0;
        }
    };
    static bool save(SKSESerializationInterface* io,std::string_view s) {
        return io->append(s.data(),static_cast<std::uint32_t>(s.size()));
    }
    static Queue& queue() {static Queue q;return q;}
    static void conflict(std::uint32_t) noexcept {}
    static void invalid(const char*,std::uint32_t) noexcept {}
    static bool fail(VMValue& value,std::uint32_t stack,bool,Invocation&) noexcept {
        value.value=false;
        return stack==53;
    }
    static std::optional<Request> arguments(std::uint32_t stack,bool detach,Invocation&) {
        if (stack!=52) return {};
        return Request{stack,0xFE123FED,true,detach,false,detach ? "" : "test.nif","Dummy",{}};
    }
};
}

extern "C" __declspec(dllexport) bool installObjects(SKSEObjectRegistry* registry)
{
    return registry && install<Adapter,false>(*registry) && install<Adapter,true>(*registry);
}
extern "C" __declspec(dllexport) bool checkJob(bool detach)
{
    Invocation call;
    const auto jobs=Adapter::queue().snapshot();
    if (jobs.size()!=1 || jobs.front()!=*Adapter::arguments(52,detach,call)) return false;
    Adapter::queue().restore({});
    return true;
}
