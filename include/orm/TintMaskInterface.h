#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>

#include <RE/Skyrim.h>

#include "orm/interop/IPluginInterface.h"
#include "orm/interop/TintData.h"

namespace orm::interop {

struct LayerTarget {
    RE::NiPointer<RE::BSGeometry> object;
    std::uint32_t index{},flags{};
    TintLayerData channels;
};

// SKEE TintMask v0. Keep the slots on the primary IPluginInterface vtable.
// Consumers and providers must agree on the MSVC x64 release STL layouts.
class TintMaskInterface : public IPluginInterface {
public:
    using Attr = std::shared_ptr<TintAttributes>;
    using ColorMap = std::map<std::int32_t,std::uint32_t>;
    using Callback = std::function<void(RE::TESObjectARMO*,RE::TESObjectARMA*,const char*,
        RE::NiPointer<RE::NiTexture>,LayerTarget&)>;

    virtual void ApplyMasks(RE::TESObjectREFR*,bool,RE::TESObjectARMO*,RE::TESObjectARMA*,
        RE::NiAVObject*,std::uint32_t,Attr,Callback = {}) = 0;
    virtual void ManageTints() = 0;
    virtual void ReleaseTints() = 0;
    virtual bool IsDyeable(RE::TESObjectARMO*) = 0;
    virtual void GetTemplateColorMap(RE::TESObjectREFR*,RE::TESObjectARMO*,ColorMap&) = 0;
    virtual void GetSlotTextureIndexMap(RE::TESObjectREFR*,RE::TESObjectARMO*,ColorMap&) = 0;
    virtual void LoadMods() = 0;
};

}  // namespace orm::interop
