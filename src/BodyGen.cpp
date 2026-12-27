#include "orm/BodyGen.h"
#include "orm/Text.h"

namespace orm {
namespace {
template<class T>
const T& choose(const std::vector<T>& values, std::mt19937& rng)
{
    return values[std::uniform_int_distribution<std::size_t>(0, values.size() - 1)(rng)];
}
}

void BodyGen::templates(std::string_view ini)
{
    eachLine(ini, [&](std::string_view line) {
        const auto pair = split(line, '=');
        if (pair.size() != 2 || pair[0].empty() || pair[0].size() > 255) return;
        std::vector<Set> sets;
        for (auto set : split(pair[1], '/')) {
            Set rows;
            for (auto row : split(set, ',')) {
                std::vector<Range> options;
                for (auto choice : split(row, '|')) {
                    const auto parts = split(choice, '@');
                    if (parts.size() != 2 || parts[0].empty() || parts[0].size() > 255) return;
                    const auto values = split(parts[1], ':');
                    const auto a = real(values.front()), b = real(values.back());
                    if (values.size() > 2 || !a || !b || std::abs(*a) > 100 || std::abs(*b) > 100) return;
                    options.push_back({std::string(parts[0]), std::min(*a, *b), std::max(*a, *b)});
                }
                rows.push_back(std::move(options));
            }
            sets.push_back(std::move(rows));
        }
        templates_.insert_or_assign(lower(pair[0]), std::move(sets));
    });
}

void BodyGen::assignments(std::string_view ini, MissingTemplate missing)
{
    eachLine(ini, [&](std::string_view line) {
        const auto pair = split(line, '=');
        if (pair.size() > 2 || rules_.size() >= 65536) return;
        const auto filters = split(pair[0], ',');
        if (filters.size() > 2) return;
        const auto target = split(filters.front(), '|');
        if (target.size() < 2 || target[0].empty()) return;
        BodyGenRule rule;
        std::size_t i = 1;
        if (lower(target[0]) != "all") {
            rule.mod = lower(target[0]);
            if (lower(target[1]) != "all") {
                rule.npc = natural(target[1], 16);
                if (!rule.npc || !*rule.npc || *rule.npc > 0xFFFFFF) return;
            }
            ++i;
        }
        if (i < target.size()) {
            const auto sex = lower(target[i]);
            if (sex == "male") rule.female = false;
            else if (sex == "female") rule.female = true;
            if (rule.female || sex == "all" || sex.empty()) ++i;
        }
        if (!rule.npc && i < target.size()) rule.race = lower(target[i++]);
        if (i != target.size()) return;
        if (filters.size() == 2) {
            for (auto faction : split(filters[1], '+')) {
                if (faction.empty()) return;
                rule.factions.emplace_back(faction);
            }
        }
        const auto rhs = pair.size() == 2 ? pair[1] : std::string_view{};
        for (auto set : split(rhs, ',')) {
            std::vector<std::string> choices;
            for (auto option : split(set, '|')) {
                auto name = lower(option);
                if (templates_.contains(name)) choices.push_back(std::move(name));
            }
            if (!choices.empty()) rule.choices.push_back(std::move(choices));
        }
        // A blank assignment can deliberately exempt an NPC from a broad rule.
        // In a runtime load, even entirely unresolved choices mask an older rule.
        if (!rule.choices.empty() || rhs.empty() || missing == MissingTemplate::maskEarlier)
            rules_.push_back(std::move(rule));
    });
}

MorphValues BodyGen::evaluate(const BodyGenRule& rule, std::mt19937& rng) const
{
    MorphValues values;
    evaluate(rule, rng, [&](const auto& name, float value) { values[name] = value; });
    return values;
}

std::uint32_t BodyGen::evaluate(const BodyGenRule& rule, std::mt19937& rng, const Apply& apply) const
{
    std::uint32_t count{};
    for (const auto& options : rule.choices) {
        if (options.empty()) continue;
        const auto it = templates_.find(choose(options, rng));
        if (it == templates_.end()) continue;
        const auto& rows = choose(it->second, rng);
        for (const auto& row : rows) {
            const auto& val = choose(row, rng);
            const auto weight = std::uniform_real_distribution<float>(val.low, val.high)(rng);
            if (weight != 0) {
                apply(val.name, weight);
                ++count;
            }
        }
    }
    return count;
}

bool BodyGenIndex::assign(const BodyGenRule& rule, std::size_t index, std::uint32_t npc,
                          bool inherits, bool inMod, std::string_view race,
                          std::span<const std::uint32_t> required, std::span<const std::uint32_t> factions)
{
    if (!npc) return false;
    // Explicit forms, including members of leveled lists, can target a child.
    // Broad filters only enumerate roots. The caller resolves the target form.
    if (!rule.npc && (inherits || !inMod || (!rule.race.empty() && lower(race) != rule.race))) return false;
    for (auto id : required) if (std::ranges::find(factions, id) == factions.end()) return false;
    auto& target = targets_[npc];
    if (!rule.female || !*rule.female) target[0] = index;
    if (!rule.female || *rule.female) target[1] = index;
    return true;
}

std::optional<std::size_t> BodyGenIndex::find(std::span<const std::uint32_t> chain, bool female) const
{
    for (auto id : chain) {
        const auto it = targets_.find(id);
        if (it != targets_.end() && it->second[female]) return it->second[female];
    }
    return {};
}

}  // namespace orm
