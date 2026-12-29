#pragma once

#include "orm/Materials.h"
#include "orm/OverlayInterface.h"
#include <functional>
#include <map>
#include <memory>
#include <mutex>

namespace orm::overlays {

using Ref=RE::TESObjectREFR*;
using Node=RE::NiNode;
using Object=RE::NiAVObject;
using Set=RE::BGSTextureSet;
using Shape=RE::BSGeometry;
using Armor=RE::TESObjectARMO*;
using Addon=RE::TESObjectARMA*;
enum class Action {install,reset,remove,relink};
enum class Region {all,body,head};
struct Batch {
    unsigned count{};
    std::string format,path;
};
enum class Membership {missing,player,absent,member};
enum class PreviewAction {apply,clear};

// Keep references opaque at the native boundary. The engine adapter owns
// all form lookups, scene changes and game-thread scheduling.
struct Bindings {
    const materials::Settings& (*settings)();
    Membership (*membership)(Ref);
    void (*change)(Ref,bool enabled,bool immediate);
    void (*erase)(Ref);
    void (*revert)();
    void (*reset)(Ref,Region,const char*,unsigned,unsigned,bool,bool);
    void (*single)(Action,const char*,const char*,Ref,Shape*,Node*,Set*,bool);
    void (*batch)(Ref,Node*,Object*,Batch,Batch,bool);
    void (*build)(Ref,Node*,Object*,unsigned,unsigned,bool);
    unsigned (*armorMask)(Armor);
    unsigned (*addonMask)(Addon);
    void (*failure)(const char*);
    bool (*preview)(Ref,PreviewAction){};
};

class Provider final : public interop::OverlayInterface {
public:
    using Callback=IOverlayInterface::OverlayInstallCallback;
    explicit Provider(Bindings bindings) : game_(bindings) {}
    skee_u32 GetVersion() override {return kCurrentPluginVersion;}
    void Revert() override {game_.revert();}
    bool HasOverlays(Ref) override;
    void AddOverlays(Ref,bool) override;
    void RemoveOverlays(Ref,bool) override;
    void RevertOverlays(Ref,bool,bool) override;
    void RevertOverlay(Ref,const char*,skee_u32,skee_u32,bool,bool) override;
    void EraseOverlays(Ref,bool) override;
    void RevertHeadOverlays(Ref,bool,bool) override;
    void RevertHeadOverlay(Ref,const char*,skee_u32,skee_u32,bool,bool) override;
    skee_u32 GetOverlayCount(OverlayType,OverlayLocation) override;
    const char* GetOverlayFormat(OverlayType,OverlayLocation) override;
    bool RegisterInstallCallback(const char*,Callback) override;
    bool UnregisterInstallCallback(const char*) override;
    void SetupOverlay(skee_u32,const char*,const char*,skee_u32,const char*,const char*,Ref,Node*,Object*) override;
    void UninstallOverlay(const char*,Ref,Node*) override;
    void InstallOverlay(const char*,const char*,Ref,Shape*,Node*,Set*) override;
    void ResetOverlay(const char*,Ref,Shape*,Node*,Set*,bool) override;
    std::string& GetDefaultTexture() override;
    void SetDefaultTexture(const std::string&) override;
    void RelinkOverlay(const char*,Ref,Shape*,Node*) override;
    void RelinkOverlays(skee_u32,const char*,skee_u32,const char*,Ref,Node*,Object*) override;
    void BuildOverlays(skee_u32,skee_u32,Ref,Node*,Object*) override;
    void RebuildOverlays(skee_u32,skee_u32,Ref,Node*,Object*) override;
    void OnAttach(Ref,Armor,Addon,Object*,bool,Node*,Node*) override;

    std::string blankTexture();
    bool hasInstallers();
    void installed(Ref,Object*,const std::function<bool()>& current={});

private:
    void enable(Ref,bool enabled,bool immediate);
    std::string& defaultPath();
    const Bindings game_;
    std::mutex defaultLock_,callbackLock_;
    std::optional<std::string> path_;
    std::map<std::string,std::shared_ptr<const Callback>> callbacks_;
};

}  // namespace orm::overlays
