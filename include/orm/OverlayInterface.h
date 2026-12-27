#pragma once

#include <cstdint>
#include <string>
#include "orm/interop/IPluginInterface.h"

namespace orm::interop {

// Additional virtual slots on the concrete Overlay v2 provider, following
// IOverlayInterface::UnregisterInstallCallback. The attachment observer
// lives in a separate base subobject on MSVC x64.
class OverlayInterface : public IOverlayInterface,public IAddonAttachmentInterface {
public:
    virtual void SetupOverlay(std::uint32_t,const char*,const char*,std::uint32_t,const char*,const char*,
        RE::TESObjectREFR*,RE::NiNode*,RE::NiAVObject*)=0;
    virtual void UninstallOverlay(const char*,RE::TESObjectREFR*,RE::NiNode*)=0;
    virtual void InstallOverlay(const char*,const char*,RE::TESObjectREFR*,RE::BSGeometry*,RE::NiNode*,
        RE::BGSTextureSet* =nullptr)=0;
    virtual void ResetOverlay(const char*,RE::TESObjectREFR*,RE::BSGeometry*,RE::NiNode*,
        RE::BGSTextureSet* =nullptr,bool=false)=0;
    virtual std::string& GetDefaultTexture()=0;
    virtual void SetDefaultTexture(const std::string&)=0;
    virtual void RelinkOverlay(const char*,RE::TESObjectREFR*,RE::BSGeometry*,RE::NiNode*)=0;
    virtual void RelinkOverlays(std::uint32_t,const char*,std::uint32_t,const char*,RE::TESObjectREFR*,
        RE::NiNode*,RE::NiAVObject*)=0;
    virtual void BuildOverlays(std::uint32_t,std::uint32_t,RE::TESObjectREFR*,RE::NiNode*,RE::NiAVObject*)=0;
    virtual void RebuildOverlays(std::uint32_t,std::uint32_t,RE::TESObjectREFR*,RE::NiNode*,RE::NiAVObject*)=0;
};

}  // namespace orm::interop
