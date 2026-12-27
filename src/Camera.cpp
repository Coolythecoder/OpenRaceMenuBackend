#include "orm/Camera.h"

#include <algorithm>
#include <cmath>

namespace orm {

bool validPosition(const Position& position)
{
    // Past this magnitude a float can no longer resolve a single game unit.
    return std::ranges::all_of(position, [](double v) { return std::abs(v) <= 0x1p24; });
}

bool applyPosition(Position& position, const PositionPatch& axes)
{
    auto next = position;
    for (std::size_t i = 0; i < axes.size(); ++i) {
        if (axes[i]) next[i] = *axes[i];
    }
    if (!validPosition(next)) return false;
    position = next;
    return true;
}

bool validOffsets(const Position& offsets)
{
    return std::ranges::all_of(offsets, [](double v) { return std::abs(v) <= 1000; });
}

bool validRotation(const Rotation& m)
{
    // Tolerate round trips through the game's floats, but reject scale, shear,
    // reflections and non-finite values.
    constexpr double tolerance = 1e-3;
    for (int row = 0; row < 3; ++row) {
        for (int other = row; other < 3; ++other) {
            double dot = 0;
            for (int col = 0; col < 3; ++col) {
                dot += m[3 * row + col] * m[3 * other + col];
            }
            const double expected = row == other ? 1.0 : 0.0;
            if (!std::isfinite(dot) || std::abs(dot - expected) > tolerance) {
                return false;
            }
        }
    }
    const double determinant = m[0] * (m[4] * m[8] - m[5] * m[7]) -
        m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
    return determinant > 0;
}

namespace camera {
namespace {
Position displacement(const Rotation& axes,const Position& offsets)
{
    Position delta{};
    for (std::size_t i=0;i<3;++i)
        for (std::size_t j=0;j<3;++j) delta[i]+=axes[3*i+j]*offsets[j];
    return delta;
}

bool valid(const Panel& panel)
{
    return validPosition(panel.position) && validPosition(panel.origin) && validPosition(panel.original) &&
        validRotation(panel.axes) && validOffsets(panel.offsets);
}

bool numericPosition(const Panel& panel,const Position& requested)
{
    if (panel.position!=requested) return false;
    const auto delta=displacement(panel.axes,panel.offsets);
    for (std::size_t i=0;i<3;++i) {
        const auto expected=panel.origin[i]+delta[i];
        if (std::abs(expected-requested[i])>1e-6) return false;
    }
    return true;
}
} // namespace

std::optional<Position> edit(const Panel& panel,const Position& requested,bool newPosition)
{
    if (!valid(panel) || !validPosition(requested)) return {};
    // Reset sends the original transform without updating panel.position.
    // The caller has already excluded menu disposal.
    if (!newPosition && requested==panel.original && (requested!=panel.position || panel.origin!=panel.original))
        return Position{};
    if (!numericPosition(panel,requested)) return {}; // keyboard pan or external writer
    return panel.offsets;
}

std::optional<Panel> Request::restore(const Panel& panel) const
{
    if (!valid(panel) || !validOffsets(offsets) || offsets==Position{} ||
        panel.origin!=panel.position || panel.offsets!=Position{}) return {};
    auto next=panel;
    next.offsets=offsets;
    const auto delta=displacement(panel.axes,offsets);
    for (std::size_t i=0;i<3;++i) {
        // Apply once to the new movie's view. Rebase later captures against
        // the current view so a tab switch or arrow pan cannot add it twice.
        if (applied) next.origin[i]-=delta[i];
        else next.position[i]+=delta[i];
    }
    if (!valid(next)) return {};
    return next;
}

std::optional<Panel> Request::restoreAt(const Panel& panel,const Position& current,
    const std::optional<Position>& captured) const
{
    if (current==panel.position) return restore(panel);
    // The camera can finish translating while the first UI task waits.
    // Only rebase a clean panel tied to the exact capture being restored.
    if (!pending || !valid(panel) || captured!=panel.origin || panel.origin!=panel.position ||
        panel.offsets!=Position{}) return {};
    return restore({panel.original,current,current,{},panel.axes});
}

std::optional<Panel> Request::beforeEdit(const Panel& panel,const Position& current,
    const Position& requested,std::optional<std::size_t> enteredAxis,
    const std::optional<Position>& captured) const
{
    // In the interval after capture a single numeric field can be edited
    // without first reading the camera. An arrow movement does not set
    // panel.position. Reset sends the original transform, possibly at zero.
    if (!pending || (panel.origin!=current && captured!=panel.origin) ||
        !valid(panel) || !numericPosition(panel,requested)) return {};
    const auto& values=panel.offsets;
    if (enteredAxis && *enteredAxis>=values.size()) return {};
    if (!enteredAxis && requested==panel.original) return {};
    for (std::size_t i=0;i<values.size();++i) {
        if (values[i]==0) continue;
        if (enteredAxis && *enteredAxis!=i) return {};
        enteredAxis=i;
    }
    if (!enteredAxis) return {};
    auto next=restore({panel.original,current,current,{},panel.axes});
    if (!next) return {};
    next->offsets[*enteredAxis]=values[*enteredAxis];
    const auto delta=displacement(panel.axes,next->offsets);
    for (std::size_t i=0;i<delta.size();++i) next->position[i]=next->origin[i]+delta[i];
    return valid(*next) ? next : std::nullopt;
}

std::optional<Panel> Request::beforeRead(const Panel& panel,const Position& current,
    const std::optional<Position>& captured) const
{
    if (!valid(panel) || !validPosition(current)) return {};
    // An immediate wheel event can read a complete, newly captured panel
    // before the first queued restore runs. Finish that exact request once.
    if (!applied) return restoreAt(panel,current,captured);
    if (panel.offsets==offsets) {
        if (panel.position==current) return {};
    } else if (panel.offsets!=Position{} || panel.origin!=panel.position) {
        return {}; // do not replace an intervening numeric edit
    }
    // Camera.zoom compares the node with its own cached position. A pan
    // outside this panel must change the local origin, never the offsets.
    return restore({panel.original,current,current,{},panel.axes});
}

void Session::begin(bool open,std::uint64_t world)
{
    ++serial_;
    world_=world;
    open_=open;
    applied_=pending_=false;
    camera_.reset();
}

std::optional<Request> Session::capture(std::uint64_t world,const Position& saved,std::uintptr_t camera)
{
    if (!open_ || world_!=world || saved==Position{} || !validOffsets(saved)) return {};
    camera_=camera;
    pending_=true;
    return Request{++serial_,saved,applied_,camera,pending_};
}

std::optional<Request> Session::observe(std::uint64_t world,const Position& saved,std::uintptr_t camera) const
{
    if (!open_ || world_!=world || camera_!=camera || saved==Position{} || !validOffsets(saved)) return {};
    return Request{serial_,saved,applied_,camera,pending_};
}

void Session::retire(std::uint64_t world,const Request& request)
{
    if (!current(world,request)) return;
    ++serial_;
    pending_=false;
    if (!applied_) camera_.reset();
}

bool Session::current(std::uint64_t world,const Request& request) const
{
    return open_ && world_==world && serial_==request.serial && camera_==request.camera;
}

bool Session::finish(std::uint64_t world,const Request& request)
{
    if (!current(world,request)) return false;
    ++serial_;
    pending_=false;
    applied_=true;
    return true;
}

bool Session::remember(std::uint64_t world,Position& saved,const Position& offsets,std::uintptr_t camera)
{
    if (!open_ || world_!=world || !validOffsets(offsets)) return false;
    ++serial_;
    pending_=false;
    applied_=true;
    camera_=camera;
    saved=offsets;
    return true;
}

} // namespace camera
}  // namespace orm
