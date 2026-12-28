#include "StateQueries.h"
#include "OverlayScene.h"
#include "orm/OverlayProvider.h"
#include "Configuration.h"
#include "Items.h"
#include "MenuEvents.h"
#include "Resources.h"
#include "orm/MenuData.h"
#include "orm/MenuLabels.h"

#include <format>
#include <mutex>

namespace orm::plugin::visuals {
const Settings& settings() {return config().overlays;}

namespace {
using Tag = RE::StaticFunctionTag*;
using Str = RE::BSFixedString;
std::mutex paintMutex;
PaintCatalog paints;

std::vector<Str> menuLabels(Tag,std::vector<Str> rows,bool category)
{
    for (auto& row: rows) {
        if (row.empty()) continue;
        const std::string_view text = row.c_str();
        // The UI asks for a hair tint using this exact stock paint row.
        if (!category && text.starts_with(menu::Warpaints::labelPrefix)) continue;
        if (text.contains('$')) row = menu::displayRow(text,category,translatedLabel).c_str();
    }
    return rows;
}

std::vector<Str> registerPaints(Tag,std::uint32_t region,std::vector<Str> rows)
{
    std::vector<Str> result;
    {
        std::scoped_lock lock(paintMutex);
        for (const auto& row : rows) {
            if (auto item = paints.registerRow(region,row.c_str())) result.emplace_back(item->c_str());
        }
    }
    return menuLabels(nullptr,std::move(result),false);
}

orm::overlays::Provider api({settings,
    [](Ref ref) {
        using State=orm::overlays::Membership;
        auto* actor=ref ? ref->As<RE::Actor>() : nullptr;
        if (!actor || !actor->GetFormID() || actor->IsDeleted()) return State::missing;
        if (actor->IsPlayerRef()) return State::player;
        return storedAppearance().overlays(subject(*actor)) ? State::member : State::absent;
    },
    [](Ref ref,bool enabled,bool immediate) {
        if (auto* actor=ref->As<RE::Actor>()) {
            setOverlayMembership(actor->GetFormID(),enabled);
            schedule(actor,immediate);
        }
    },
    [](Ref ref) {
        if (ref->GetFormID() && ref->IsActor()) setOverlayMembership(ref->GetFormID(),false);
    },
    layers::resetMembership,layers::reset,layers::single,layers::batch,layers::build,
    [](Armor item) {return static_cast<unsigned>(item->GetSlotMask().underlying());},
    [](Addon part) {return static_cast<unsigned>(part->GetSlotMask().underlying());},
    [](const char* key) {SKSE::log::warn("Overlay callback {} failed",key);}
});
}  // namespace

std::string blankTexture() {return api.blankTexture();}
IOverlayInterface& overlays() {return api;}
bool hasInstallers() {return api.hasInstallers();}

void resetPaintCatalog()
{
    std::scoped_lock lock(paintMutex);
    paints = {};
}

void installed(Ref ref,RE::NiAVObject* object,const std::function<bool()>& current)
{
    api.installed(ref,object,current);
}

void initialize()
{
    SKSE::log::info("Overlays body {}, hands {}, feet {}, face {}",settings().count(0,false),
        settings().count(1,false),settings().count(2,false),settings().count(3,false));
}

bool registerScaleform(RE::GFxMovieView* movie, RE::GFxValue* root)
{
    if (!movie || !root || !root->IsObject()) return true;
    constexpr const char* region[]{"body","hand","feet","face"};
    root->SetMember("bEnableOverlays",settings().enabled);
    for (unsigned i = 0; i < 4; ++i) {
        RE::GFxValue counts;
        movie->CreateObject(&counts);
        counts.SetMember("iNumOverlays",static_cast<double>(settings().configured(i,false)));
        counts.SetMember("iSpellOverlays",static_cast<double>(settings().configured(i,true)));
        root->SetMember(region[i],counts);
    }
    root->SetMember("bPlayerOnly",settings().playerOnly);
    return items::registerMenu(movie,root);
}

void publish(RE::Actor& actor)
{
    constexpr const char* names[]{"RSM_AddBodyTints","RSM_AddHandTints","RSM_AddFeetTints","RSM_AddFaceTints"};
    const auto data=storedAppearance().materialsFor(subject(actor),Kind::node);
    for (unsigned i = 0; i < 4; ++i) {
        std::vector<std::string> rows;
        for (unsigned j = 0; j < settings().count(i,false); ++j) {
            const auto p = paint(data,{i,j,false});
            rows.push_back(std::format("{};;{};;{};;{}",256+i,p.color,p.texture,p.glow));
        }
        sendMenu(names[i],std::move(rows));
    }
}

bool change(RE::Actor& actor, std::string_view event, std::string_view text, float value)
{
    const auto address = menu::tintSlot(value);
    if (!address || address->type < 256 || address->index >= settings().count(address->type - 256,false)) return false;
    const Overlay slot{address->type - 256,address->index,false};
    bool changed{};
    edit(subject(actor),[&](auto& data) {
        auto p = paint(data,slot);
        if (event == "RSM_OverlayTextureChange") {
            std::scoped_lock lock(paintMutex);
            changed = paints.select(data,slot,text);
            return;
        } else {
            auto color = menu::color(text);
            if (!color) return;
            if (event == "RSM_OverlayGlowColorChange") p.glow = *color;
            else if (event == "RSM_OverlayColorChange") p.color = *color;
            else return;
        }
        changed = setPaint(data,slot,p);
    });
    if (changed) schedule(&actor,true);
    return changed;
}

bool registerScripts(RE::BSScript::IVirtualMachine* vm)
{
    vm->RegisterFunction("ORMPaintRows", "CharGen", registerPaints);
    vm->RegisterFunction("ORMMenuLabels", "CharGen", menuLabels);
    vm->RegisterFunction("GetNumBodyOverlays", "NiOverride", +[](Tag) {return settings().configured(0,false);});
    vm->RegisterFunction("GetNumHandOverlays", "NiOverride", +[](Tag) {return settings().configured(1,false);});
    vm->RegisterFunction("GetNumFeetOverlays", "NiOverride", +[](Tag) {return settings().configured(2,false);});
    vm->RegisterFunction("GetNumFaceOverlays", "NiOverride", +[](Tag) {return settings().configured(3,false);});
    vm->RegisterFunction("GetNumSpellBodyOverlays", "NiOverride", +[](Tag) {return settings().configured(0,true);});
    vm->RegisterFunction("GetNumSpellHandOverlays", "NiOverride", +[](Tag) {return settings().configured(1,true);});
    vm->RegisterFunction("GetNumSpellFeetOverlays", "NiOverride", +[](Tag) {return settings().configured(2,true);});
    vm->RegisterFunction("GetNumSpellFaceOverlays", "NiOverride", +[](Tag) {return settings().configured(3,true);});
    vm->RegisterFunction("AddOverlays", "NiOverride", +[](Tag,Ref ref) {api.AddOverlays(ref,false);});
    vm->RegisterFunction("HasOverlays", "NiOverride", +[](Tag,Ref ref) {return api.HasOverlays(ref);});
    vm->RegisterFunction("RemoveOverlays", "NiOverride", +[](Tag,Ref ref) {api.RemoveOverlays(ref,false);});
    vm->RegisterFunction("RevertOverlays", "NiOverride", +[](Tag,Ref ref) {api.RevertOverlays(ref,false,false);});
    vm->RegisterFunction("RevertOverlay", "NiOverride", +[](Tag,Ref ref,Str name,skee_u32 a,skee_u32 b) {
        api.RevertOverlay(ref,name.c_str(),a,b,false,false);
    });
    vm->RegisterFunction("RevertHeadOverlays", "NiOverride", +[](Tag,Ref ref) {api.RevertHeadOverlays(ref,false,false);});
    vm->RegisterFunction("RevertHeadOverlay", "NiOverride", +[](Tag,Ref ref,Str name,skee_u32 a,skee_u32 b) {
        api.RevertHeadOverlay(ref,name.c_str(),a,b,false,false);
    });
    return true;
}

}  // namespace orm::plugin::visuals
