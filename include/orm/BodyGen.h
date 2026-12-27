#pragma once

#include "orm/AppearanceData.h"
#include <functional>
#include <random>
#include <span>
#include <unordered_map>

namespace orm {

struct BodyGenRule {
    std::string mod;
    std::optional<std::uint32_t> npc;
    std::optional<bool> female;
    std::string race;
    std::vector<std::string> factions;
    std::vector<std::vector<std::string>> choices;
};

// Keys are resolved base form IDs. The index has no dependency on live actors
// or pointers into the rules vector, and is immutable after data load.
class BodyGenIndex {
public:
    bool assign(const BodyGenRule& rule, std::size_t index, std::uint32_t npc,
                bool inherits, bool inMod, std::string_view race,
                std::span<const std::uint32_t> required, std::span<const std::uint32_t> factions);
    [[nodiscard]] std::optional<std::size_t> find(std::span<const std::uint32_t> chain, bool female) const;
    [[nodiscard]] std::size_t size() const { return targets_.size(); }
    [[nodiscard]] std::array<std::size_t,2> candidates() const
    {
        std::array<std::size_t,2> counts{};
        for (const auto& entry:targets_)
            for (std::size_t i=0;i<counts.size();++i) counts[i]+=entry.second[i].has_value();
        return counts;
    }
private:
    using Choices = std::array<std::optional<std::size_t>, 2>;
    std::unordered_map<std::uint32_t, Choices> targets_;
};

class BodyGen {
public:
    void templates(std::string_view ini);
    enum class MissingTemplate { skip, maskEarlier };
    void assignments(std::string_view ini, MissingTemplate missing = MissingTemplate::skip);
    const std::vector<BodyGenRule>& rules() const { return rules_; }
    [[nodiscard]] std::size_t templateCount() const {return templates_.size();}
    [[nodiscard]] MorphValues evaluate(const BodyGenRule& rule, std::mt19937& rng) const;
    using Apply = std::function<void(const std::string&, float)>;
    std::uint32_t evaluate(const BodyGenRule& rule, std::mt19937& rng, const Apply& apply) const;
private:
    struct Range { std::string name; float low; float high; };
    using Set = std::vector<std::vector<Range>>;
    std::map<std::string, std::vector<Set>> templates_;
    std::vector<BodyGenRule> rules_;
};

}  // namespace orm
