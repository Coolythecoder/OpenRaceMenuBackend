#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace orm {

// Scaleform numbers are doubles. Validate the whole request before writing any
// part of a game transform. Camera.as uses row-major, right-handed matrices.
using Position = std::array<double, 3>;
using PositionPatch = std::array<std::optional<double>, 3>;
using Rotation = std::array<double, 9>;

[[nodiscard]] bool validPosition(const Position& position);
[[nodiscard]] bool applyPosition(Position& position, const PositionPatch& axes);
// Horizontal, distance and height in the editor's local camera axes.
// Camera.as accepts [-1000,1000] for each component.
[[nodiscard]] bool validOffsets(const Position& offsets);
[[nodiscard]] bool validRotation(const Rotation& rotation);

namespace camera {

// Snapshot of a fully captured OpenRaceMenu camera, never a game object.
struct Panel {
    Position original, origin, position, offsets;
    Rotation axes;
};

[[nodiscard]] std::optional<Position> edit(const Panel& panel,const Position& requested,
    bool newPosition=false);

// No engine state is retained across calls. A new capture, an edit, closing
// the editor and changing worlds each invalidate an outstanding UI task.
struct Request {
    std::uint64_t serial;
    Position offsets;
    bool applied;
    std::uintptr_t camera{};
    bool pending{};
    [[nodiscard]] std::optional<Panel> restore(const Panel& panel) const;
    [[nodiscard]] std::optional<Panel> restoreAt(const Panel& panel,const Position& current,
        const std::optional<Position>& captured) const;
    [[nodiscard]] std::optional<Panel> beforeEdit(const Panel& panel,const Position& current,
        const Position& requested,std::optional<std::size_t> enteredAxis={},
        const std::optional<Position>& captured={}) const;
    [[nodiscard]] std::optional<Panel> beforeRead(const Panel& panel,const Position& current,
        const std::optional<Position>& captured={}) const;
};

class Session {
public:
    void begin(bool open,std::uint64_t world);
    [[nodiscard]] std::optional<Request> capture(std::uint64_t world,const Position& saved,std::uintptr_t camera=0);
    [[nodiscard]] std::optional<Request> observe(std::uint64_t world,const Position& saved,std::uintptr_t camera) const;
    void retire(std::uint64_t world,const Request& request);
    [[nodiscard]] bool current(std::uint64_t world,const Request& request) const;
    [[nodiscard]] bool finish(std::uint64_t world,const Request& request);
    [[nodiscard]] bool remember(std::uint64_t world,Position& saved,const Position& offsets,std::uintptr_t camera=0);
private:
    std::uint64_t world_{},serial_{};
    bool open_{},applied_{},pending_{};
    std::optional<std::uintptr_t> camera_;
};
} // namespace camera
}  // namespace orm
