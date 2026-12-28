// SPDX-License-Identifier: GPL-3.0-or-later
#include "EditorEntry.h"
#include "Appearance.h"
#include "GameQueue.h"
#include "FaceRuntime.h"
#include "MenuEvents.h"
#include "PlayerTints.h"
#include "Presets.h"
#include "State.h"
#include "orm/EditorEntry.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <tuple>

namespace orm::plugin::entry {
namespace {
std::mutex mutex;
menu::EditorEntry state;
using Face=menu::PlayerFace;

std::int64_t now()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

quest::Mask snapshotMask(const RE::TintMask* mask)
{
    if (!mask || !std::isfinite(mask->alpha) || mask->alpha<0 || mask->alpha>1 ||
        !mask->texture || mask->texture->textureName.size()>1024) return {UINT32_MAX,0,{}};
    const auto& c=mask->color;
    const auto color=(static_cast<std::uint32_t>(std::lround(mask->alpha*255))<<24) |
        (std::uint32_t{c.red}<<16) | (std::uint32_t{c.green}<<8) | c.blue;
    return {mask->type.underlying(),color,mask->texture->textureName.c_str()};
}

std::optional<Face> read(RE::PlayerCharacter& player)
{
    auto* npc=player.GetActorBase();
    if (!npc || npc->IsDeleted() || !npc->race || !npc->faceData || npc->GetSex()>=RE::SEXES::kTotal)
        return {};
    Face out;
    out.identity={stateGeneration(),player.GetFormID(),npc->GetFormID(),npc->race->GetFormID(),
        static_cast<std::uint32_t>(npc->GetSex())};
    static_assert(std::tuple_size_v<decltype(out.presets)> ==RE::TESNPC::FaceData::Parts::kTotal);
    static_assert(std::tuple_size_v<decltype(out.morphs)> ==RE::TESNPC::FaceData::Morphs::kTotal);
    std::ranges::copy(npc->faceData->parts,out.presets.begin());
    std::ranges::copy(npc->faceData->morphs,out.morphs.begin());
    out.weight=npc->weight;
    if (const auto* head=npc->headRelatedData) {
        if (head->faceDetails && !head->faceDetails->IsDynamicForm()) out.texture=head->faceDetails->GetFormID();
        if (head->hairColor && !head->hairColor->IsDynamicForm()) out.palette=head->hairColor->GetFormID();
    }
    const bool overlays=npc->HasOverlays();
    auto** parts=overlays ? npc->GetBaseOverlays() : npc->headParts;
    const auto count=overlays ? npc->GetNumBaseOverlays() : static_cast<std::uint32_t>(npc->numHeadParts);
    if (count>256 || (count && !parts)) return {};
    std::array<bool,7> seen{};
    for (std::uint32_t i=0;i<count;++i) {
        auto* part=parts[i];
        if (!part || part->IsDeleted() || part->IsExtraPart()) continue;
        const auto type=part->type.underlying();
        if (type>=out.parts.size()) continue;
        // Multiple parts of one type cannot be selected by ChangeHeadPart.
        out.parts[type]=seen[type] || part->IsDynamicForm() ? 0 : part->GetFormID();
        seen[type]=true;
    }
    const auto& runtime=playerTints(player);
    const auto& masks=runtime.tintMasks;
    if (masks.size()<=128) {
        out.masks.reserve(masks.size());
        for (const auto* mask:masks) out.masks.push_back(snapshotMask(mask));
        const auto* views=runtime.overlayTintMasks;
        if (views && views->size()<=128) {
            const auto n=std::min(masks.size(),views->size());
            out.preview.reserve(n);
            for (std::uint32_t i=0;i<n;++i) {
                const auto* mask=masks[i];
                const auto* view=(*views)[i];
                out.preview.push_back({snapshotMask(view),view==mask,
                    mask && view && mask->texture==view->texture});
            }
        }
    }
    return out;
}

template<class T>
T* resolve(RE::FormID id)
{
    auto* result=RE::TESForm::LookupByID<T>(id);
    if (!result || result->IsDeleted() || result->IsDynamicForm())
        throw std::runtime_error("A saved gameplay face form is no longer available");
    return result;
}
} // namespace

void reset(bool playing)
{
    std::scoped_lock lock(mutex);
    state.reset(playing);
}
void open(std::uint64_t session)
{
    std::scoped_lock lock(mutex);
    state.open(session,now());
}
void cancel(bool possibleReadback)
{
    std::scoped_lock lock(mutex);
    state.cancel(possibleReadback);
}

void waitForGeometry(std::uint64_t session)
{
    std::scoped_lock lock(mutex);
    if (state.waitForGeometry(session,now()))
        SKSE::log::info("Editor entry waiting for selected face geometry");
}

static void checkGeometry(const menu::EditorEntry::Retry& ticket)
{
    auto* ui=RE::UI::GetSingleton();
    if (!ui || !ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME) ||
        ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) return;
    auto* player=RE::PlayerCharacter::GetSingleton();
    if (!player || player->IsDeleted() || !player->Is3DLoaded()) return;
    auto live=read(*player);
    if (!live || !live->valid()) return;
    if (live->identity!=ticket.identity) {
        std::scoped_lock lock(mutex);
        state.complete(ticket);
        return;
    }
    const auto current=actorLook(*player);
    {
        std::scoped_lock lock(mutex);
        if (!state.accepts(ticket,live->identity)) return;
    }
    // Reapply only current custom face layers. Do not restore native
    // fields again, touch hair, reload a preset or rebuild sliders.
    if (applyFaceChanges(*player,current,false,FacePass::retry)) {
        std::scoped_lock lock(mutex);
        if (!state.accepts(ticket,live->identity)) return;
        state.complete(ticket);
        SKSE::log::info("Editor entry face geometry available on check {}",ticket.attempts);
    } else if (ticket.attempts==8) {
        SKSE::log::info("Editor entry selected face geometry still unavailable after eight checks");
    }
}
void sample()
{
    if (!isGameThread()) return;
    const auto [ticket,geometry]=[] {
        std::scoped_lock lock(mutex);
        return std::pair{state.sampling(),state.probe(now())};
    }();
    if (geometry) {
        try {checkGeometry(*geometry);}
        catch (const std::exception& e) {
            std::scoped_lock lock(mutex);
            state.complete(*geometry);
            SKSE::log::warn("Editor entry geometry check failed: {}",e.what());
        }
    }
    if (!ticket) return;
    auto* ui=RE::UI::GetSingleton();
    if (!ui || ui->IsMenuOpen(RE::RaceSexMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) ||
        ui->IsMenuOpen(RE::MainMenu::MENU_NAME)) return;
    auto* player=RE::PlayerCharacter::GetSingleton();
    // Head geometry may be hidden in first person. All sampled values
    // come from the actual player and NPC records, never from that mesh.
    auto face=player && !player->IsDeleted() && player->Is3DLoaded() ? read(*player) : std::nullopt;
    if (face && !face->parts[static_cast<unsigned>(RE::BGSHeadPart::HeadPartType::kFace)]) face.reset();
    std::scoped_lock lock(mutex);
    state.observe(*ticket,std::move(face),now());
}

bool restore(std::uint64_t session,RE::PlayerCharacter& player,RE::RaceSexMenu& menu)
{
    if (!isGameThread()) {cancel();return false;}
    const auto live=read(player);
    if (!live || !live->valid()) {cancel();return false;}
    const auto [saved,revision]=[&] {
        std::scoped_lock lock(mutex);
        return std::pair{state.take(session,live->identity),state.revision()};
    }();
    if (!saved) {
        SKSE::log::info("Editor entry has no eligible gameplay snapshot for this session");
        return false;
    }
    auto diff=menu::faceDifferences(*saved,*live);
    SKSE::log::info("Editor entry compared gameplay face: morphs {}, presets {}, weight {}, head parts {}, "
        "face texture {}, hair palette {}, tints {}, preview tints {}, skipped slots {}",
        diff.morphs,diff.presets,diff.weight,diff.parts.size(),diff.texture,diff.palette,diff.tints.size(),diff.preview.size(),diff.skipped);
    if (!diff.changed()) return true;

    // Validate all changed form IDs before any form writes. Never run
    // assign() or import a file here. They would replace subsequent Sculpt,
    // OBody, override and transform changes.
    auto* npc=player.GetActorBase();
    if (!npc || saved->identity.world!=stateGeneration()) return false;
    Appearance forms;
    for (const auto& [type,id]:diff.parts) {
        auto* part=resolve<RE::BGSHeadPart>(id);
        if (part->type.underlying()!=type || part->IsExtraPart())
            throw std::runtime_error("A gameplay head part changed type");
        forms.parts.push_back(part);
    }
    if (diff.texture) forms.texture=resolve<RE::BGSTextureSet>(saved->texture);
    auto* palette=diff.palette ? resolve<RE::BGSColorForm>(saved->palette) : nullptr;
    Preset changed;
    if (diff.morphs) changed.morphs.assign(saved->morphs.begin(),saved->morphs.end());
    if (diff.presets) changed.presets.assign(saved->presets.begin(),saved->presets.end());
    if (diff.weight) changed.weight=saved->weight;
    if (palette || diff.rebuild()) applyPlayerPreset(changed,forms);
    if (palette) npc->SetHairColor(palette);
    const bool rebuild=diff.rebuild();
    if (rebuild) {
        rebuildSliders(menu,player);
        // Rebuilding can allocate new tint arrays, even for a slot
        // which had been unchanged before the native face was restored.
        const auto after=read(player);
        {
            std::scoped_lock lock(mutex);
            if (!state.current(session,revision)) return false;
        }
        if (!after || !after->valid() || after->identity!=saved->identity)
            throw std::runtime_error("Player identity changed during slider rebuild");
        diff=menu::faceDifferences(*saved,*after);
    }
    if (!diff.tints.empty() || !diff.preview.empty()) setEntryTints(player,diff.tints,diff.preview);
    if (rebuild) {
        player.DoReset3D(true);
    }
    if (palette || rebuild) player.UpdateHairColor();
    if (!diff.tints.empty() || !diff.preview.empty()) updateTints(player);
    requestRefresh(player.GetFormID());
    SKSE::log::info("Editor entry restored changed gameplay face fields");
    return true;
}
} // namespace orm::plugin::entry
