#include "orm/OverlayProvider.h"
#include "orm/MenuData.h"

#include <algorithm>
#include <array>

namespace orm::overlays {
namespace {
// Suppress repeated delivery for the same pending node. Nested installs
// of other nodes are valid, but must not exhaust the game thread stack.
struct Delivery {
    const Provider* provider{};
    Ref ref{};
    Object* object{};
    bool operator==(const Delivery&) const = default;
};
thread_local std::array<Delivery,16> active{};
}  // namespace

bool Provider::RegisterInstallCallback(const char* key,Callback fn)
{
    if (!key || !*key || !fn) return false;
    std::scoped_lock lock(callbackLock_);
    return callbacks_.emplace(key,std::make_shared<const Callback>(fn)).second;
}

bool Provider::UnregisterInstallCallback(const char* key)
{
    std::scoped_lock lock(callbackLock_);
    return key && callbacks_.erase(key)!=0;
}

bool Provider::hasInstallers()
{
    std::scoped_lock lock(callbackLock_);
    return !callbacks_.empty();
}

void Provider::installed(Ref ref,Object* object,const std::function<bool()>& current)
{
    if (!ref || !object) return;
    const Delivery delivery{this,ref,object};
    if (std::ranges::find(active,delivery)!=active.end()) return;
    const auto free=std::ranges::find(active,Delivery{});
    if (free==active.end()) return;
    *free=delivery;
    struct Release {Delivery& item; ~Release() {item={};}} release{*free};

    decltype(callbacks_) snapshot;
    {
        std::scoped_lock lock(callbackLock_);
        snapshot=callbacks_;
    }
    for (const auto& [key,record]:snapshot) {
        if (current && !current()) break;
        {
            // Registration identity matters when the same key and pointer
            // were removed and registered again during this notification.
            std::scoped_lock lock(callbackLock_);
            const auto registered=callbacks_.find(key);
            if (registered==callbacks_.end() || registered->second!=record) continue;
        }
        try {(*record)(ref,object);}
        catch (...) {if (game_.failure) game_.failure(key.c_str());}
    }
}

std::string& Provider::defaultPath()
{
    if (!path_) path_.emplace(game_.settings().defaultTexture);
    return *path_;
}

std::string& Provider::GetDefaultTexture()
{
    std::scoped_lock lock(defaultLock_);
    return defaultPath();
}

void Provider::SetDefaultTexture(const std::string& path)
{
    if (path.size()>1024 || !menu::texture(path)) return;
    std::scoped_lock lock(defaultLock_);
    defaultPath()=path;
}

std::string Provider::blankTexture()
{
    std::scoped_lock lock(defaultLock_);
    const auto& path=defaultPath();
    return !path.empty() && menu::texture(path) ? path : game_.settings().defaultTexture;
}

void Provider::enable(Ref ref,bool enabled,bool immediate)
{
    if (!ref) return;
    const auto state=game_.membership(ref);
    if (state==Membership::member || state==Membership::absent) game_.change(ref,enabled,immediate);
}

bool Provider::HasOverlays(Ref ref)
{
    const auto state=ref ? game_.membership(ref) : Membership::missing;
    return state==Membership::player || state==Membership::member;
}

void Provider::AddOverlays(Ref ref,bool immediate)
{
    if (ref && !immediate && game_.preview && game_.preview(ref,PreviewAction::apply)) return;
    enable(ref,true,immediate);
}
void Provider::RemoveOverlays(Ref ref,bool immediate) {enable(ref,false,immediate);}

void Provider::RevertOverlays(Ref ref,bool diffuse,bool immediate)
{
    if (ref) game_.reset(ref,Region::all,nullptr,0,0,diffuse,immediate);
}

void Provider::RevertOverlay(Ref ref,const char* name,skee_u32 armor,skee_u32 addon,bool diffuse,bool immediate)
{
    if (ref && name) game_.reset(ref,Region::body,name,armor,addon,diffuse,immediate);
}

void Provider::EraseOverlays(Ref ref,bool immediate)
{
    if (!ref) return;
    if (!immediate && game_.preview && game_.preview(ref,PreviewAction::clear)) return;
    RevertOverlays(ref,true,immediate);
    game_.erase(ref);
}

void Provider::RevertHeadOverlays(Ref ref,bool diffuse,bool immediate)
{
    if (ref) game_.reset(ref,Region::head,nullptr,0,0,diffuse,immediate);
}

void Provider::RevertHeadOverlay(Ref ref,const char* name,skee_u32 part,skee_u32 shader,bool diffuse,bool immediate)
{
    if (ref && name) game_.reset(ref,Region::head,name,part,shader,diffuse,immediate);
}

skee_u32 Provider::GetOverlayCount(OverlayType type,OverlayLocation where)
{
    if (type!=OverlayType::Normal && type!=OverlayType::Spell) return 0;
    return game_.settings().configured(static_cast<unsigned>(where),type==OverlayType::Spell);
}

const char* Provider::GetOverlayFormat(OverlayType type,OverlayLocation where)
{
    static constexpr const char* formats[2][4]{
        {"Body [Ovl{}]","Hands [Ovl{}]","Feet [Ovl{}]","Face [Ovl{}]"},
        {"Body [SOvl{}]","Hands [SOvl{}]","Feet [SOvl{}]","Face [SOvl{}]"}};
    const unsigned region=static_cast<unsigned>(where),group=static_cast<unsigned>(type);
    return region<4 && group<2 ? formats[group][region] : nullptr;
}

void Provider::SetupOverlay(skee_u32 count,const char* file,const char* format,skee_u32 spells,
    const char* spellFile,const char* spellFormat,Ref ref,Node* root,Object* object)
{
    game_.batch(ref,root,object,{count,format ? format : "",file ? file : ""},
        {spells,spellFormat ? spellFormat : "",spellFile ? spellFile : ""},false);
}

void Provider::UninstallOverlay(const char* name,Ref ref,Node* root)
{
    game_.single(Action::remove,name,nullptr,ref,nullptr,root,nullptr,false);
}

void Provider::InstallOverlay(const char* name,const char* file,Ref ref,Shape* source,Node* root,Set* set)
{
    game_.single(Action::install,name,file,ref,source,root,set,false);
}

void Provider::ResetOverlay(const char* name,Ref ref,Shape* source,Node* root,Set* set,bool diffuse)
{
    game_.single(Action::reset,name,nullptr,ref,source,root,set,diffuse);
}

void Provider::RelinkOverlay(const char* name,Ref ref,Shape* source,Node* root)
{
    game_.single(Action::relink,name,nullptr,ref,source,root,nullptr,false);
}

void Provider::RelinkOverlays(skee_u32 count,const char* format,skee_u32 spells,const char* spellFormat,
    Ref ref,Node* root,Object* object)
{
    game_.batch(ref,root,object,{count,format ? format : "",{}},{spells,spellFormat ? spellFormat : "",{}},true);
}

void Provider::BuildOverlays(skee_u32 armor,skee_u32 addon,Ref ref,Node* root,Object* object)
{
    game_.build(ref,root,object,armor,addon,false);
}

void Provider::RebuildOverlays(skee_u32 armor,skee_u32 addon,Ref ref,Node* root,Object* object)
{
    game_.build(ref,root,object,armor,addon,true);
}

void Provider::OnAttach(Ref ref,Armor item,Addon part,Object* object,bool,Node* skeleton,Node* root)
{
    if (!ref || !item || !part || !object || !game_.settings().enabled ||
        (game_.settings().playerOnly && !HasOverlays(ref))) return;
    BuildOverlays(game_.armorMask(item),game_.addonMask(part),ref,root ? root : skeleton,object);
}
}  // namespace orm::overlays
