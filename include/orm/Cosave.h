#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>

namespace orm::cosave {

inline constexpr std::uint32_t provider = 0x4F524D42; // ORMB
// ORMB 0.15+ writes a v1 PLAN before the other records. Its count lets
// the reader detect an interrupted SKSE write even at a record boundary.
// Older ORMB providers skip this extension and read the unchanged payloads.
inline constexpr std::uint32_t plan = 0x504C414E;
inline constexpr std::size_t maxRecords = 1'048'576;
inline std::uint32_t plannedRecords(std::size_t looks,bool names,bool pending,bool offsets=false)
{
    // Include BODY and ITEM. The PLAN counts its followers only.
    const std::size_t fixed=2+std::size_t(names)+std::size_t(pending)+std::size_t(offsets);
    if (looks>maxRecords-1-fixed) throw std::length_error("Too many ORMB records");
    return static_cast<std::uint32_t>(fixed+looks);
}
inline constexpr std::uint32_t body = 0x424F4459;
inline constexpr std::uint32_t emptyNames = 0x424E414D; // BNAM, cleared names with no keys
inline constexpr std::uint32_t item = 0x4954454D;
inline constexpr std::uint32_t look = 0x4C4F4F4B;
inline constexpr std::uint32_t face = 0x46414345;
inline constexpr std::uint32_t attachment = 0x41545441; // ATTA, only while a Papyrus call is waiting
inline constexpr std::uint32_t view = 0x56494557; // VIEW, optional relative editor camera offsets
inline constexpr std::size_t maxJson = 32 * 1024 * 1024;

// LOOK and FACE share a budget, including their five-byte subject headers.
// Check before addition so a bad length cannot wrap the running total.
class AppearanceBudget {
public:
    static constexpr std::size_t header = sizeof(std::uint32_t) + sizeof(std::uint8_t);
    static constexpr std::size_t limit = 128 * 1024 * 1024;

    void record(std::size_t bytes)
    {
        if (bytes <= header || bytes > maxJson + header || bytes > limit - used_) {
            throw std::length_error("Appearance exceeds record or cumulative co-save limit");
        }
        used_ += bytes;
    }
    void json(std::size_t bytes)
    {
        if (bytes > maxJson) throw std::length_error("Appearance JSON exceeds co-save limit");
        record(header + bytes);
    }
    [[nodiscard]] std::size_t used() const {return used_;}
private:
    std::size_t used_{};
};

}  // namespace orm::cosave
