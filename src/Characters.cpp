#include "orm/Characters.h"
#include "orm/MenuData.h"
#include "orm/Materials.h"
#include "orm/Skeleton.h"
#include <charconv>
#include <map>
#include <tuple>
#include <utility>
#include "orm/PresetFiles.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace orm::characters {
namespace {

std::string normalized(std::string_view requested)
{
    std::string value(requested);
    std::ranges::replace(value,'\\','/');
    if (lower(std::string_view(value).substr(0,5)) == "data/") value.erase(0,5);
    return value;
}

bool relative(std::string_view path)
{
    if (path.empty() || path.size() > 1024) return false;
    for (;;) {
        const auto slash = path.find('/');
        if (!files::component(path.substr(0,slash))) return false;
        if (slash == path.npos) return true;
        path.remove_prefix(slash+1);
    }
}

// The original OpenRaceMenu 1.0.1 browser sends its temporary DDS name
// through IPresetInterface. Recognize only the generated request shape.
// This is a dispatch marker, never a path to read, store or write.
bool previewTint(std::string_view requested)
{
    if (requested.size()>1024) return false;
    const auto normalizedPath=lower(normalized(requested));
    std::string_view name=normalizedPath;
    constexpr std::string_view prefix="textures/interface/openrm/cache/presets/preset-";
    constexpr std::string_view suffix="-tint.dds";
    if (name.size()<prefix.size()+suffix.size()+5 || !name.starts_with(prefix) || !name.ends_with(suffix))
        return false;
    name.remove_prefix(prefix.size());
    name.remove_suffix(suffix.size());
    // Decimal process ID, session tick and request serial.
    std::uint32_t pid{};
    std::uint64_t tick{},serial{};
    const auto field=[&](auto& value,char delimiter) {
        const auto* end=name.data()+name.size();
        const auto [next,error]=std::from_chars(name.data(),end,value);
        if (error!=std::errc{}) return false;
        if (!delimiter) return next==end;
        if (next==end || *next!=delimiter) return false;
        name.remove_prefix(static_cast<std::size_t>(next-name.data())+1);
        return true;
    };
    return field(pid,'-') && pid && field(tick,'-') && field(serial,0);
}

// Applying a preset updates each registered skin property. Clearing the
// node list is a different operation and never erases equipment settings.
// The same address rules apply to the backend's optional ormEquipment rows.
template<class Row,class Key>
std::vector<Row> mergeSlots(const std::vector<Row>& before,const std::vector<Row>& incoming,Key key)
{
    if (incoming.empty()) return before;
    std::vector<Row> result;
    std::map<decltype(key(incoming.front())),std::size_t> slots;
    auto add=[&](const Row& row) {
        const auto [it,added]=slots.try_emplace(key(row),result.size());
        if (added) {
            if (result.size()>=4096) throw std::length_error("Too many preset override targets");
            result.push_back(row);
            return;
        }
        materials::mergeProperties(result[it->second].values,row.values);
    };
    for (const auto& row:before) add(row);
    for (const auto& row:incoming) add(row);
    return result;
}

}  // namespace

MappedColors::Fields MappedColors::released(const AppearanceData& current) const
{
    Fields result{current.hair,current.faceTextures};
    if (current.hair==applied_.hair) result.hair=before_.hair;
    // Missing, present-but-empty and present-with-a-path are all distinct.
    // A foreign write to one slot cannot block restoration of another.
    for (const auto& [index,path]:applied_.textures) {
        const auto live=current.faceTextures.find(index);
        if (live==current.faceTextures.end() || live->second!=path) continue;
        if (const auto old=before_.textures.find(index);old!=before_.textures.end())
            result.textures[index]=old->second;
        else result.textures.erase(index);
    }
    for (const auto& [index,path]:before_.textures)
        if (!applied_.textures.contains(index)) result.textures.try_emplace(index,path);
    return result;
}

void MappedColors::record(const AppearanceData& before,const AppearanceData& after)
{
    // Keep the pre-preset baseline for fields we still own, and capture
    // the intervening writer's value for anything they changed.
    Fields next{after.hair,after.faceTextures};
    before_=released(before);
    applied_=std::move(next);
}

void MappedColors::restore(AppearanceData& current) const
{
    auto result=released(current);
    current.hair=result.hair;
    current.faceTextures.swap(result.textures);
}

std::optional<File> File::parse(std::string_view requested,std::string_view texture)
{
    if (requested.size() > 1024 || texture.size() > 1024) return {};
    File file;
    file.slot = normalized(requested);
    auto key = lower(file.slot);
    if (!relative(file.slot) || !key.starts_with("skse/plugins/chargen/")) return {};
    file.binary = key.ends_with(".slot");
    if (!file.binary && !key.ends_with(".jslot")) return {};
    if (key.size() - key.rfind('/') <= (file.binary ? 6U : 7U)) return {};
    if (!texture.empty()) {
        file.tint = normalized(texture);
        if (!relative(file.tint) || !menu::texture(file.tint) || !lower(file.tint).starts_with("textures/chargen/") ||
            file.tint.size()-file.tint.rfind('/') <= 5) return {};
    }
    return file;
}

std::optional<Preset> readPreset(const File& file,bool allowFallback,const ReadBytes& read)
{
    auto bytes=read(file.slot);
    if (file.binary) return bytes ? std::optional{parseLegacyPreset(*bytes)} : std::nullopt;
    if (bytes) {
        // A present but malformed .jslot is a JSON load failure too. Do
        // not recover from I/O or allocation errors by selecting another file.
        try {return parsePreset(*bytes);}
        catch (const std::invalid_argument&) {if (!allowFallback) throw;}
        catch (const nlohmann::json::exception&) {if (!allowFallback) throw;}
    }
    if (!allowFallback || !lower(file.slot).ends_with(".jslot")) return {};
    auto legacy=file.slot.substr(0,file.slot.size()-6)+".slot";
    bytes=read(legacy);
    return bytes ? std::optional{parseLegacyPreset(*bytes)} : std::nullopt;
}

std::size_t prepareBody(Preset& preset,const ActivePlugin& active)
{
    if (preset.extra.body.empty()) return 0;
    std::map<std::string,bool,obm::NameLess> plugins;
    const auto available=[&](const std::string& key) {
        const auto dot=key.rfind('.');
        if (dot==std::string::npos) return true;
        const auto suffix=std::string_view(key).substr(dot+1);
        const obm::NameEqual equal;
        if (!equal(suffix,"esp") && !equal(suffix,"esm") && !equal(suffix,"esl")) return true;
        auto [entry,fresh]=plugins.try_emplace(key);
        if (fresh) entry->second=active(key);
        return entry->second;
    };
    std::size_t skipped{};
    BodyMorphs resolved;
    for (const auto& [name,values]:preset.extra.body) {
        obm::Keys kept;
        values.inOrder([&](const std::string& key,float value) {
            if (available(key)) kept.emplace(key,value);
            else ++skipped;
        });
        if (kept.empty()) continue;
        if (preset.bodyRegistrationOrder) {
            resolved.emplace(name,std::move(kept));
        } else {
            // PresetInterface builds a table in file order, then visits
            // that table to register keys with BodyMorphInterface.
            auto& keys=resolved[name];
            for (const auto& [key,value]:kept) keys.emplace(key,value);
        }
    }
    preset.extra.body.swap(resolved);
    preset.bodyRegistrationOrder=true;
    return skipped;
}

void Provider::Revert()
{
    try {if (callbacks_.reset) callbacks_.reset();} catch (...) {}
}
bool Provider::SavePreset(const char* path,const char* tint,RE::Actor* actor)
try {
    if (!path || !actor) return false;
    const auto file = File::parse(path,tint ? tint : "");
    return file && !file->binary && callbacks_.save(*file,*actor);
} catch (...) {return false;}

bool Provider::LoadPreset(const char* path,const char* tint,RE::Actor* actor,Flags flags)
try {
    if (!path || !actor || (static_cast<std::uint32_t>(flags) & ~std::uint32_t(kPresetApplyAll))) return false;
    if (tint && previewTint(tint)) {
        if (flags!=kPresetApplyAll || !callbacks_.preview) return false;
        const auto file=File::parse(path);
        return file && !file->binary && lower(file->slot).starts_with("skse/plugins/chargen/presets/") &&
            callbacks_.preview(file->slot,*actor);
    }
    const auto file = File::parse(path,tint ? tint : "");
    return file && callbacks_.load(*file,*actor,flags);
} catch (...) {return false;}

AppearanceData select(const AppearanceData& before,const AppearanceData& incoming,Flags flags)
{
    auto result = incoming;
    if (!(flags & IPresetInterface::kPresetApplyOverrides)) {
        result.overrides = before.overrides;
        result.gear = before.gear;
        result.overlays = before.overlays;
    } else {
        result.gear=mergeSlots(before.gear,incoming.gear,[](const GearOverride& row) {
            return std::tuple{row.weapon,row.weapon && row.firstPerson,
                lower(row.item),lower(row.addon),lower(row.node)};
        });
        // Original presets do not have an explicit overlay membership field.
        // Honor an authored false, otherwise keep a registered owner.
        if (!incoming.overlays && (before.overlays.value_or(false) || incoming.overrides.empty()))
            result.overlays=before.overlays;
    }
    if (!(flags & IPresetInterface::kPresetApplyBodyMorphs)) result.body.clear();
    if (!(flags & IPresetInterface::kPresetApplyTransforms)) result.transforms = before.transforms;
    if (flags & IPresetInterface::kPresetApplySkinOverrides) {
        result.skin=mergeSlots(before.skin,incoming.skin,[](const SkinOverride& row) {
            return std::pair{row.firstPerson,row.slotMask};
        });
    } else result.skin=before.skin;
    return result;
}

Assignment prepare(AppearanceData selected,Destination target)
{
    skeleton::discard(selected);
    auto body=std::exchange(selected.body,{}); // stored in BODY, never in LOOK
    if (target==Destination::npc && !selected.overlays && !selected.overrides.empty())
        selected.overlays=true;
    // Preview actors are private NPCs even when previewing a player preset.
    // Opt in only actual overlay nodes and preserve an explicit opt-out.
    if (target==Destination::preview && !selected.overlays && materials::active(selected,false))
        selected.overlays=true;
    const auto bytes=target!=Destination::preview && !selected.empty() ? serializeAppearance(selected).size() : 0;
    return {std::move(selected),std::move(body),target,bytes};
}

}  // namespace orm::characters
