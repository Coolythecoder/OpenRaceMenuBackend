#include "Bindings.h"
#include "FaceRuntime.h"
#include "Services.h"
#include "orm/Sliders.h"
#include "orm/Text.h"

#include <set>

namespace orm::plugin {
namespace {

// Read the current model for each query. Other scripts also append sliders,
// and OpenRaceMenu recycles all of their IDs on a race or sex change.
std::string activeCallback(const Params& p, std::uint32_t id)
{
    RE::GFxValue model;
    if (id < 1000 || !p.movie->GetVariable(&model, "_root.OpenRaceMenu.model")) return {};
    return addonCallback(model, id);
}

struct SliderData {
    std::uint32_t type{}, index{};
    std::optional<face::Slider::Kind> subType;
    std::optional<std::uint32_t> partType;
    std::vector<RE::BGSHeadPart*> parts;
};

std::optional<SliderData> findSlider(const Params& p, RE::RaceSexMenu& menu)
{
    if (!p.args[0].IsNumber()) return {};
    const auto id = unsignedId(p.args[0].GetNumber());
    if (!id) return {};
    const auto callback = activeCallback(p, *id);
    auto* player = RE::PlayerCharacter::GetSingleton();
    auto* base = player ? player->GetActorBase() : nullptr;
    if (!base) return {};
    SliderData result;
    if (const auto* native = nativeSlider(menu.GetRuntimeData(), base->GetSex(), *id)) {
        result.type = native->type;
        result.index = native->index;
        const auto& groups = menu.GetRuntimeData().headParts;
        if (native->type == RE::RaceMenuSlider::kTypeHeadPart && native->index < std::size(groups)) {
            result.partType = native->index;
            const auto& list = groups[native->index];
            if (!list.empty()) result.parts.assign(list.begin(), list.end());
        }
        return result;
    }
    if (callback.empty()) return {};
    const auto info = faceSliderInfo(*base, callback, result.parts);
    if (!info) return {};
    result.type = RE::RaceMenuSlider::kTypeDoubleMorph;
    result.index = info->index;
    result.subType = info->subType;
    result.partType = info->partType;
    return result;
}

// File zero is the origin of a form, even if later plugins override its data.
const char* sourceName(const RE::TESForm& form)
{
    const auto* file = form.GetFile(0);
    return file ? file->GetFilename().data() : "Unknown plugin";
}

}  // namespace

void getSliderData(Params& p, RE::RaceSexMenu& menu)
{
    const auto slider = findSlider(p, menu);
    if (!slider || !p.args[1].IsNumber() || !std::isfinite(p.args[1].GetNumber())) {
        return;
    }
    p.movie->CreateObject(p.retVal);
    p.retVal->SetMember("type", slider->type);
    // Mask and color sliders use index even when they have no head parts.
    p.retVal->SetMember("index", slider->index);
    if (slider->subType) p.retVal->SetMember("subType", static_cast<std::uint32_t>(*slider->subType));
    if (!slider->partType) return;
    const auto& slots = slider->parts;
    p.retVal->SetMember("parts", static_cast<std::uint32_t>(slots.size()));
    const auto index = unsignedId(p.args[1].GetNumber());
    if (index && *index < slots.size()) {
        if (const auto* part = slots[*index]) {
            p.retVal->SetMember("formId", part->GetFormID());
            setString(p, *p.retVal, "partName", part->formEditorID.c_str());
        }
    }
}

void getSliderPartData(Params& p, RE::RaceSexMenu& menu)
{
    const auto slider = findSlider(p, menu);
    if (!slider) {
        return;
    }
    RE::GFxValue parts, tags;
    p.movie->CreateArray(&parts);
    p.movie->CreateArray(&tags);
    std::set<std::string> sources;
    FormTags::Labels filters;
    if (slider->partType) {
        filters=services::labels(*slider->partType);
        visitParts(slider->parts, [&](std::uint32_t index, const RE::BGSHeadPart& part) {
            const auto name = partLabel(part.fullName.c_str(), part.formEditorID.c_str(),true);
            const auto* source = sourceName(part);
            sources.insert(source);

            RE::GFxValue row, rowTags, sourceText;
            p.movie->CreateObject(&row);
            p.movie->CreateArray(&rowTags);
            p.movie->CreateString(&sourceText, source);
            for (const auto& value : services::tags(part.GetFormID())) {
                if (value == source) continue;
                RE::GFxValue tag;
                p.movie->CreateString(&tag,value.c_str());
                rowTags.PushBack(tag);
            }
            rowTags.PushBack(sourceText);
            row.SetMember("tags", rowTags);
            row.SetMember("source", sourceText);
            row.SetMember("index", index);
            row.SetMember("formId", part.GetFormID());
            setString(p, row, "name", name.c_str());
            parts.PushBack(row);
        });
    }
    const auto addFilter=[&](const std::string& source,const std::string& label) {
        RE::GFxValue tag;
        p.movie->CreateObject(&tag);
        setString(p, tag, "name", source.c_str());
        setString(p, tag, "label", label.c_str());
        tags.PushBack(tag);
    };
    std::set<std::string> listed;
    for (const auto& [name,label]:filters) {
        listed.insert(lower(name));
        addFilter(name,label);
    }
    for (const auto& source:sources) if (!listed.contains(lower(source))) addFilter(source,source);
    p.movie->CreateObject(p.retVal);
    p.retVal->SetMember("parts", parts);
    p.retVal->SetMember("tags", tags);
}

void getModName(Params& p)
{
    const auto id = movieBits(p.args[0].GetNumber());
    auto* data=RE::TESDataHandler::GetSingleton();
    if (!id || !data || (*id >> 24)==0xFF) return;
    const auto index=static_cast<std::uint8_t>(*id >> 24);
    const auto* file=index==0xFE ?
        data->LookupLoadedLightModByIndex(static_cast<std::uint16_t>((*id >> 12)&0xFFF)) :
        data->LookupLoadedModByIndex(index);
    if (file) p.movie->CreateString(p.retVal,file->GetFilename().data());
}

}  // namespace orm::plugin
