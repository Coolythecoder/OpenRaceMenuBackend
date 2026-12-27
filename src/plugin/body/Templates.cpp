#include "Body.h"
#include "../Resources.h"
#include "orm/BodyGen.h"
#include "orm/Preset.h"
#include "orm/Text.h"

#include <REX/W32/KERNEL32.h>
#include <atomic>
#include <format>
#include <memory>
#include <unordered_set>

namespace orm::plugin::body {
namespace {

struct Distribution {
    BodyGen definitions;
    BodyGenIndex targets;
    bool automatic{};
};
std::atomic<std::shared_ptr<const Distribution>> distribution;

template<class F>
void visitTargets(RE::TESForm* first, F consider)
{
    std::vector<RE::TESForm*> pending;
    std::unordered_set<RE::FormID> seen;
    const auto add = [&](RE::TESForm* form) {
        if (form && seen.size() < 65536 && seen.insert(form->GetFormID()).second)
            pending.push_back(form);
    };
    add(first);
    while (!pending.empty()) {
        auto* next = pending.back();
        pending.pop_back();
        if (auto* npc = next->As<RE::TESNPC>()) {
            consider(npc);
        } else if (const auto* list = next->As<RE::TESLevCharacter>()) {
            if (!list->entries.data() || list->numEntries > list->entries.size()) continue;
            for (std::size_t i = 0; i < list->numEntries; ++i) add(list->entries[i].form);
        }
    }
}

void resolve(Distribution& result, RE::TESDataHandler& data, std::size_t index)
{
    const auto& rule = result.definitions.rules()[index];
    const auto* file = rule.mod.empty() ? nullptr : data.LookupModByName(rule.mod);
    if (!rule.mod.empty() && (!file || file->GetCompileIndex() == 0xFF)) return;

    std::vector<RE::FormID> required, factions;
    for (const auto& token : rule.factions) {
        auto* form = assetForm(token);
        if (form && form->Is(RE::FormType::Faction)) required.push_back(form->GetFormID());
    }
    auto consider = [&](RE::TESNPC* npc) {
        if (!npc) return;
        const auto id = npc->GetFormID();
        const bool inMod = !file || file->IsFormInMod(id);
        auto* race = rule.race.empty() ? nullptr : npc->GetRace();
        factions.clear();
        if (!required.empty()) {
            for (const auto& rank : npc->factions)
                if (rank.faction) factions.push_back(rank.faction->GetFormID());
        }
        result.targets.assign(rule, index, id, npc->faceNPC != nullptr, inMod,
            race ? race->formEditorID.c_str() : "", required, factions);
    };
    if (rule.npc && file) {
        const auto id = runtimeFormId(*rule.npc, file->GetPartialIndex());
        visitTargets(RE::TESForm::LookupByID(id), consider);
    } else {
        for (auto* npc : data.GetFormArray<RE::TESNPC>()) consider(npc);
    }
}
}  // namespace

void loadTemplates()
try {
    auto next = std::make_shared<Distribution>();
    const auto files = activeFiles();
    for (auto leaf : {std::string_view("templates.ini"), std::string_view("morphs.ini")}) {
        for (const auto* file : files) {
            const auto path = std::format("Meshes\\actors\\character\\BodyGenData\\{}\\{}", file->GetFilename(), leaf);
            if (auto ini = resource(path)) {
                if (leaf == "templates.ini") next->definitions.templates(*ini);
                else next->definitions.assignments(*ini, BodyGen::MissingTemplate::maskEarlier);
            }
        }
    }
    const auto count = next->definitions.rules().size();
    if (auto* data = RE::TESDataHandler::GetSingleton()) {
        for (std::size_t i = 0; i < count; ++i) resolve(*next, *data, i);
    }
    next->automatic = next->targets.size() && !REX::W32::GetModuleHandleW(L"OBody.dll");
    SKSE::log::info("BodyGen loaded {} rules for {} NPC bases, automatic assignment {}",
        count, next->targets.size(), next->automatic);
    distribution.store(std::move(next));
} catch (const std::exception& e) {
    SKSE::log::error("BodyGen template load rejected: {}", e.what());
}

TemplateCounts templateCounts()
{
    const auto table=distribution.load();
    if (!table) return {};
    return {table->definitions.templateCount(),table->targets.candidates()};
}

bool useBodyGen()
{
    const auto table = distribution.load();
    return table && table->automatic;
}

std::uint32_t evaluateTemplates(RE::TESObjectREFR* ref, bool onlyIfEmpty)
{
    const auto table = distribution.load();
    if (!ref || !table || !table->targets.size() || (onlyIfEmpty && !table->automatic)) return 0;
    auto* object = ref->GetBaseObject();
    auto* base = object ? object->As<RE::TESNPC>() : nullptr;
    if (!base) return 0;
    const bool female = base->GetSex() == RE::SEXES::kFemale;
    std::array<RE::FormID, 128> chain{};
    std::size_t length{};
    for (; base && length < chain.size(); base = base->faceNPC) {
        const auto id = base->GetFormID();
        if (std::find(chain.data(), chain.data() + length, id) != chain.data() + length) break;
        chain[length++] = id;
    }
    const auto index = table->targets.find({chain.data(), length}, female);
    if (!index) return 0;

    thread_local std::mt19937 rng{std::random_device{}()};
    obm::Values selected;
    const auto count = table->definitions.evaluate(table->definitions.rules()[*index], rng,
        [&](const auto& name, float value) { selected[name] = value; });
    return values().applyKey(ref->GetFormID(), "RSMBodyGen", selected, onlyIfEmpty) ? count : 0;
}

}  // namespace orm::plugin::body
