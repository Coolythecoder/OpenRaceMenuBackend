#pragma once

#include "orm/MenuData.h"
#include "orm/Preset.h"

#include <cmath>
#include <mutex>
#include <stdexcept>
#include <span>
#include <utility>

namespace orm::quest {

struct Mask {
    std::uint32_t type{},color{};
    std::string texture;
};

struct Appearance {
    std::uint64_t generation{};
    std::optional<std::uint32_t> hair;
    std::vector<Mask> masks;
};

// RaceMenu stores these values on the saved quest, outside SKSE's SKEE
// section. Never apply by index alone after a race or tint mod change.
inline std::vector<Tint> recover(const Appearance& source,std::span<const Mask> current,
    std::size_t& skipped)
{
    std::vector<Tint> result;
    if (source.masks.size()>128) throw std::invalid_argument("Too many saved quest masks");
    for (std::uint32_t i=0; i<source.masks.size(); ++i) {
        const auto& row=source.masks[i];
        if (!row.color && row.texture.empty()) continue;
        if (i>=current.size() || row.type>=15 || row.type!=current[i].type ||
            (!row.texture.empty() && !menu::texture(row.texture))) {
            ++skipped;
            continue;
        }
        // In the old quest zero and an empty string mean leave that part
        // unchanged. An alpha-zero RGB value can still be a valid color.
        if ((row.color && row.color!=current[i].color) ||
            (!row.texture.empty() && row.texture!=current[i].texture))
            result.push_back({i,row.color ? row.color : current[i].color,row.texture});
    }
    return result;
}

// Papyrus OnPlayerLoadGame and SKSE post-load can arrive in either order.
// Consume the saved quest at most once and only after a successful SKEE
// import. Current ORMB, failed loads and new games always take precedence.
class Recovery {
public:
    void reset(std::uint64_t generation)
    {
        std::scoped_lock guard(mutex_);
        generation_=generation;
        pending_.reset();
        phase_=Phase::loading;
    }
    std::optional<Appearance> submit(Appearance value)
    {
        std::scoped_lock guard(mutex_);
        if (value.generation!=generation_ || phase_==Phase::done || pending_) return {};
        pending_=std::move(value);
        return consume();
    }
    std::optional<Appearance> finish(std::uint64_t generation,bool imported)
    {
        std::scoped_lock guard(mutex_);
        if (generation!=generation_ || phase_!=Phase::loading) return {};
        phase_=imported ? Phase::ready : Phase::done;
        if (!imported) pending_.reset();
        return consume();
    }
private:
    enum class Phase {loading,ready,done};
    std::optional<Appearance> consume()
    {
        if (phase_!=Phase::ready || !pending_) return {};
        phase_=Phase::done;
        return std::exchange(pending_,{});
    }
    std::mutex mutex_;
    std::uint64_t generation_{};
    Phase phase_{Phase::done};
    std::optional<Appearance> pending_;
};

// GetAngleZ in the native engine is in radians. Papyrus Math.Sin/Cos
// take degrees. Use the same world-space offset as the preview quest.
inline std::optional<std::array<float,3>> lightOffset(float angle,float height)
{
    if (!std::isfinite(angle) || !std::isfinite(height) || height<=0) return {};
    return std::array<float,3>{60.F*std::sin(angle),60.F*std::cos(angle),height};
}

}  // namespace orm::quest
