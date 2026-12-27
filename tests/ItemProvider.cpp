// SPDX-License-Identifier: GPL-3.0-or-later
#include <RE/Skyrim.h>
#include "orm/interop/ItemInterface.h"

namespace {
using namespace orm;
using Sink=RE::BSTEventSink<RE::TESUniqueIDChangeEvent>;
dyes::Store data({
    [](RE::TESObjectREFR*,IItemDataInterface::Identifier&,bool) {return dyes::Identity{20,37,6};},
    [](dyes::ID id) {return reinterpret_cast<RE::TESForm*>(std::uintptr_t{id});}
});
unsigned transfers{},removals{},attachments{};
void changed(dyes::Identity old,dyes::ID next)
{
    // The callback may query the store without recursively taking its lock.
    if (data.find(old,false)) return;
    if (old==dyes::Identity{20,37,6} && next==47 && data.find({47,37,123},false)) ++transfers;
    if (old==dyes::Identity{47,37,123} && !next && !data.tracks(47)) ++removals;
}
class ItemProbe final : public interop::ItemInterface {
public:
    ItemProbe():ItemInterface(data,changed) {}
    void OnAttach(RE::TESObjectREFR*,RE::TESObjectARMO*,RE::TESObjectARMA*,RE::NiAVObject*,
        bool first,RE::NiNode*,RE::NiNode*) override
    {
        if (first && data.tracks(20)) ++attachments;
    }
} probe;
}
extern "C" __declspec(dllexport) IPluginInterface* itemProbe()
{
    return &probe;
}
extern "C" __declspec(dllexport) bool itemLayout(void* sink,void* attach,std::size_t id)
{
    return sink==static_cast<Sink*>(&probe) && attach==static_cast<IAddonAttachmentInterface*>(&probe)
        && id==sizeof(IItemDataInterface::Identifier);
}
extern "C" __declspec(dllexport) bool itemCounts(unsigned expected)
{
    return transfers==expected && removals==expected && attachments==expected;
}
