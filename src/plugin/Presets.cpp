#include "Presets.h"
#include "Appearance.h"
#include "State.h"
#include "MenuEvents.h"
#include "EditorEntry.h"
#include "PlayerTints.h"
#include "orm/PresetFiles.h"
#include "orm/Characters.h"
#include "orm/MovieNumbers.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace orm::plugin {
namespace {

struct Player {
    RE::PlayerCharacter* actor = RE::PlayerCharacter::GetSingleton();
    RE::TESNPC* npc = actor ? actor->GetActorBase() : nullptr;

    Player()
    {
        if (!npc || npc->IsDeleted() || !npc->race || npc->race->IsDeleted() || npc->GetSex() >= RE::SEXES::kTotal) {
            throw std::runtime_error("Current player appearance is unavailable");
        }
    }
};

std::string requestPath(const Params& p)
{
    const auto& file = p.args[0];
    const auto& json = p.args[p.argCount - 1];
    if (!file.IsString() || !file.GetString() || !json.IsBool() ||
        (p.argCount == 3 && (!p.args[1].IsObject() || p.args[1].IsArray()))) {
        throw std::invalid_argument("Invalid preset request");
    }
    return file.GetString();
}

// OpenRaceMenu first reads a preset on hover and then reads it again after
// confirmation. The second call precedes any GameDelegate race/sex changes.
std::optional<Target> selectedTarget(const Params& p, const std::string& path)
{
    RE::GFxValue choices, choice, race, sex;
    if (!p.movie->GetVariable(&choices, "_root.OpenRaceMenu.presetBrowser.view.choices") ||
        !choices.IsObject() || !choices.GetMember(path.c_str(), &choice) || !choice.IsObject()) {
        return std::nullopt;
    }
    if (!choice.GetMember("race", &race) || !race.IsNumber() ||
        !choice.GetMember("sex", &sex) || !sex.IsNumber()) {
        throw std::runtime_error("Missing preset race or sex");
    }
    const auto id = movieBits(race.GetNumber());
    auto* target = id ? RE::TESForm::LookupByID<RE::TESRace>(*id) : nullptr;
    const auto gender = unsignedId(sex.GetNumber());
    if (!target || target->IsDeleted() || !gender || *gender >= RE::SEXES::kTotal) {
        throw std::runtime_error("Invalid selected preset context");
    }
    return Target{target, *gender};
}

void retireStaleColors(Params& p)
{
    RE::GFxValue sync;
    if (!p.movie->GetVariable(&sync,"_root.OpenRaceMenu.presets.sync")) return;
    const auto result=menu::retirePreset(sync,presetOwner(),[&](RE::GFxValue& empty) {
        RE::GFxValue tints;
        p.movie->CreateObject(&empty);
        p.movie->CreateArray(&tints);
        return empty.IsObject() && tints.IsArray() && empty.SetMember("tints",tints);
    });
    if (result==menu::SyncResult::retired) SKSE::log::info("Retired superseded preset color callback");
    if (result==menu::SyncResult::refused) SKSE::log::warn("Movie refused to retire superseded preset colors");
}

struct MaskEdit {
    RE::TintMask* mask;
    RE::TintMask* overlay;
    std::uint32_t argb;
    RE::BSFixedString texture;
};

enum class MaskTarget { both, base, preview };
std::vector<MaskEdit> prepareMasks(RE::PlayerCharacter& player, const std::vector<Tint>& tints,
    MaskTarget target=MaskTarget::both)
{
    std::vector<MaskEdit> result;
    // Both arrays shift in 1.7.99+. CommonLib 7.2's GetOverlayTintMask
    // helper only accounts for 1.6.629, so use its versioned data accessor.
    auto& runtime = playerTints(player);
    auto& masks = runtime.tintMasks;
    auto* overlays = runtime.overlayTintMasks;
    for (const auto& tint : tints) {
        auto* mask = tint.index < masks.size() ? masks[tint.index] : nullptr;
        if (!mask) {
            if ((tint.color >> 24) != 0) {
                throw std::runtime_error("Active tint slot unavailable: " + std::to_string(tint.index));
            }
            continue;
        }
        auto* overlay = overlays && tint.index < overlays->size() ? (*overlays)[tint.index] : nullptr;
        if (target==MaskTarget::preview) {
            if (!overlay || overlay==mask || overlay->type!=mask->type ||
                (overlay->texture==mask->texture && !tint.texture.empty()))
                throw std::runtime_error("Preview tint slot changed: " + std::to_string(tint.index));
            mask=overlay;
        }
        if (target!=MaskTarget::both) overlay=nullptr;
        const auto usable = [&](const RE::TintMask& m) {
            return m.texture && (!tint.texture.empty() || !m.texture->textureName.empty());
        };
        if ((tint.color >> 24) && (!usable(*mask) || (overlay && !usable(*overlay)))) {
            throw std::runtime_error("Active tint has no texture: " + std::to_string(tint.index));
        }
        result.push_back({mask, overlay, tint.color, RE::BSFixedString(tint.texture.c_str())});
    }
    return result;
}

void applyMask(RE::TintMask& mask, const MaskEdit& edit)
{
    mask.color.red = static_cast<std::uint8_t>(edit.argb >> 16);
    mask.color.green = static_cast<std::uint8_t>(edit.argb >> 8);
    mask.color.blue = static_cast<std::uint8_t>(edit.argb);
    mask.alpha = static_cast<float>(edit.argb >> 24) / 255.0F;
    if (mask.texture && !edit.texture.empty()) {
        mask.texture->textureName = edit.texture;
    }
}

void applyMasks(RE::TESNPC& npc, const std::vector<MaskEdit>& masks)
{
    for (const auto& edit : masks) {
        applyMask(*edit.mask, edit);
        if (edit.overlay && edit.overlay != edit.mask) {
            applyMask(*edit.overlay, edit);
        }
        if (edit.mask->type == RE::TintMask::Type::kSkinTone) {
            RE::NiColorA skin{};
            npc.SetSkinFromTint(&skin, edit.mask, true);
        }
    }
}

void apply(const Player& player, const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite = {})
{
    auto& npc = *player.npc;
    const auto masks = prepareMasks(*player.actor, preset.tints);
    applyFace(npc, preset, forms, beforeWrite);
    applyMasks(npc, masks);
    npc.AddChange(RE::TESNPC::ChangeFlags::kFace);
}

}  // namespace

menu::PresetEpoch presetEpoch() noexcept
{
    return {stateGeneration(),playerPresetRevision()};
}

menu::PresetOwner presetOwner()
{
    const auto epoch=presetEpoch();
    auto* player=RE::PlayerCharacter::GetSingleton();
    auto* npc=player ? player->GetActorBase() : nullptr;
    if (!npc || npc->IsDeleted() || !npc->race || npc->race->IsDeleted()) return {};
    return {epoch,npc->GetFormID(),npc->race->GetFormID(),static_cast<std::uint32_t>(npc->GetSex())};
}

void applyPlayerPreset(const Preset& preset, const Appearance& forms,
    const std::function<void()>& beforeWrite)
{
    apply(Player{},preset,forms,beforeWrite);
}

void setEntryTints(RE::PlayerCharacter& player,const std::vector<Tint>& base,const std::vector<Tint>& preview)
{
    auto* npc=player.GetActorBase();
    if (!npc) return;
    // Validate both lists against the current arrays before changing either.
    // Preview-only edits must not select a permanent skin color on the NPC.
    const auto primary=prepareMasks(player,base,MaskTarget::base);
    const auto secondary=prepareMasks(player,preview,MaskTarget::preview);
    if (!primary.empty()) {
        applyMasks(*npc,primary);
        npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
    }
    for (const auto& edit:secondary) applyMask(*edit.mask,edit);
}

void setTints(RE::PlayerCharacter& player, const std::vector<Tint>& tints)
{
    if (auto* npc = player.GetActorBase()) {
        applyMasks(*npc, prepareMasks(player, tints));
        npc->AddChange(RE::TESNPC::ChangeFlags::kFace);
    }
}

void validateTints(RE::PlayerCharacter& player,const std::vector<Tint>& tints)
{
    (void)prepareMasks(player,tints);
}

void rebuildSliders(RE::RaceSexMenu& menu, RE::PlayerCharacter& player)
{
    using LoadSliders = void* (*)(RE::RaceSexMenu*, std::uintptr_t, std::uint8_t);
    static REL::Relocation<LoadSliders> rebuild{REL::RelocationID(51534, 52409)};
    rebuild(&menu, reinterpret_cast<std::uintptr_t>(player.GetBaseObject()), 0);
}

void PresetSession::save(Params& p, RE::RaceSexMenu& menu)
{
    flushMenu(menu);
    pending.reset();
    const auto path = requestPath(p);
    const Player player;
    const auto preset = capturePreset(*player.actor, *player.npc);
    const auto runtime=REL::Module::get().version().pack();
    const auto binary=!p.args[1].GetBool();
    const auto bytes=binary ? serializeLegacyPreset(preset,runtime,skseVersion) : serializePreset(preset,runtime,skseVersion);
    if (!writePresetFile(gameRoot(),path,bytes,true,binary)) {
        throw std::runtime_error("Could not save preset " + path);
    }
    if (binary) SKSE::log::info("Legacy .slot omits Sculpt, body morphs, overlays and transforms by design");
    p.retVal->SetBoolean(false);
    SKSE::log::info("Saved {} ({} head parts, {} tints)", path, preset.parts.size(), preset.tints.size());
}

void PresetSession::read(Params& p, RE::RaceSexMenu&)
{
    pending.reset();
    const auto path = requestPath(p);
    const auto bytes = readPresetFile(gameRoot(), path);
    if (!bytes) {
        throw std::runtime_error("Could not read preset " + path);
    }
    auto preset = p.args[2].GetBool() ? parsePreset(*bytes) : parseLegacyPreset(*bytes);
    const auto source=presetOwner();
    const auto target = selectedTarget(p, path);
    const auto forms = resolveAppearance(preset, target, face::PresetUse::browser);
    describePreset(p, preset, forms.parts, false);
    if (source!=presetOwner()) throw std::runtime_error("Player changed during preset preview");
    pending = Pending{path, std::move(preset), p.args[2].GetBool(), source, target ? target->race->GetFormID() : 0,
        target ? target->sex : 0};
    p.retVal->SetBoolean(false);
}

void PresetSession::load(Params& p, RE::RaceSexMenu& menu)
{
    // Use the exact document that passed ReadPreset even if the file was
    // replaced during the asynchronous race/sex change. Re-resolve all forms.
    auto request = std::exchange(pending, std::nullopt);
    const auto path = requestPath(p);
    const bool json=p.args[2].GetBool();
    if (request && request->path==path && request->json!=json)
        throw std::runtime_error("Preset format changed after preview");
    if (!request || request->path!=path) {
        const auto bytes=readPresetFile(gameRoot(),path);
        if (!bytes) throw std::runtime_error("Could not read preset "+path);
        request=Pending{path,json ? parsePreset(*bytes) : parseLegacyPreset(*bytes),json};
    }
    // Presets.as flushes the final slider event immediately before
    // LoadPreset. Drain its native queue before taking the merge snapshot.
    flushMenu(menu);
    const Player player;
    const auto owner=presetOwner();
    // A confirmed browser load may intentionally switch race and sex.
    if (!owner.valid() || (request->source.valid() && (owner.epoch.world!=request->source.epoch.world ||
        owner.base!=request->source.base))) throw std::runtime_error("Preset preview belongs to a different player");
    const Target current{player.npc->race, player.npc->GetSex()};
    if (request->targetRace && (current.race->GetFormID() != request->targetRace ||
            current.sex != request->targetSex)) {
        throw std::runtime_error("Player context changed while applying preset");
    }
    auto& preset = request->preset;
    const auto forms = resolveAppearance(preset, current, face::PresetUse::browser);
    // Resolve and bound the material merge before making any change to the
    // live actor. Isolated previews never borrow the player's registrations.
    auto look=characters::select(snapshot(subject(*player.actor)),preset.extra,
        IPresetInterface::kPresetApplyAll);
    look.hair=preset.hairColor;
    const auto staged=characters::prepare(std::move(look),characters::Destination::player);
    checkAssignment(*player.actor,staged);
    RE::GFxValue browser;
    const bool openMenu=p.movie->GetVariable(&browser,"_root.OpenRaceMenu.presets") && browser.IsObject();
    describePreset(p, preset, forms.parts, true);
    // The movie can call back into native code while filling the result.
    if (owner!=presetOwner() || player.actor!=RE::PlayerCharacter::GetSingleton() ||
        player.npc!=player.actor->GetActorBase()) throw std::runtime_error("Player changed during preset load");
    entry::cancel();
    apply(player, preset, forms);
    assign(*player.actor,staged);
    SKSE::log::info("Applied {} ({} head parts, {} tints)", path, forms.parts.size(), preset.tints.size());
    const auto applied=presetOwner();
    refresh=menu::PresetTints{applied,std::move(request->preset.tints)};
    if (openMenu) setString(p,p.args[1],menu::presetStamp,applied.stamp().c_str());
    p.retVal->SetBoolean(false);
}

void PresetSession::reload(Params& p, RE::RaceSexMenu& menu)
{
    // Capture RequestTintSave before Skyrim rebuilds either mask array.
    flushMenu(menu);
    const auto owner=presetOwner();
    const bool requested=refresh.has_value();
    auto state=menu::PresetTints::take(refresh,owner);
    if (!owner.valid() || (requested && !state)) {
        retireStaleColors(p);
        SKSE::log::info("Skipped slider refresh for a superseded preset");
        return;
    }
    const Player player;
    // AE RaceSexMenu::LoadSliders, as documented by the public SKEE binding.
    // Presets.as invokes this once after the 500 ms appearance update.
    rebuildSliders(menu, *player.actor);
    if (owner!=presetOwner() || player.actor!=RE::PlayerCharacter::GetSingleton() ||
        player.npc!=player.actor->GetActorBase()) {
        retireStaleColors(p);
        SKSE::log::info("Player changed during slider rebuild");
        return;
    }
    // Vanilla may recreate the tint arrays. The original RaceMenu restores
    // these via scripts. Re-resolve the slots from native data instead.
    try {
        if (state) applyMasks(*player.npc, prepareMasks(*player.actor, state->slots));
    } catch (const std::exception& e) {
        SKSE::log::warn("Tint refresh skipped: {}", e.what());
    }
    player.actor->DoReset3D(true);
    player.actor->UpdateHairColor();
    player.actor->UpdateSkinColor();
    requestRefresh(player.actor->GetFormID());
    // Also check the movie payload if a second native LoadPreset has
    // replaced the first refresh or another caller consumed it already.
    retireStaleColors(p);
    SKSE::log::info("Refreshed player model and RaceSexMenu sliders");
}

}  // namespace orm::plugin
