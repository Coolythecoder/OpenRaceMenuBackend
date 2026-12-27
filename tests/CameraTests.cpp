#include "orm/Camera.h"

#include <cmath>
#include <iostream>
#include <limits>

namespace {
bool editorView()
{
    using namespace orm;
    using namespace orm::camera;
    constexpr Position base{1,2,3},desired{5.25,-8.5,12.75};
    constexpr Rotation axes{0,-1,0,1,0,0,0,0,1};
    Panel frame{base,base,base,{},axes};
    Session session;
    Position saved=desired;
    if (session.capture(1,saved)) return false;
    session.begin(true,1);
    const auto first=session.capture(1,saved),second=session.capture(1,saved);
    if (!first || !second || !session.current(1,*second) || session.current(1,*first) ||
        session.finish(1,*first) || session.finish(2,*second)) return false;
    const auto start=second->restore(frame);
    if (!start || start->position!=Position{9.5,7.25,15.75} || start->origin!=base ||
        start->original!=base || start->offsets!=desired || edit(*start,start->position)!=desired ||
        edit(*start,{0,0,0}) || edit(*start,base)!=Position{} ||
        !session.finish(1,*second) || session.finish(1,*second)) return false;
    // A read can arrive between Camera.capture and a queued UI restore.
    // Only a current, completed panel and matching camera can consume it.
    {
        Session read;
        read.begin(true,10);
        if (read.observe(10,desired,2)) return false;
        const auto pending=read.capture(10,desired,2);
        if (!pending || read.observe(11,desired,2) || read.observe(10,desired,3)) return false;
        read.retire(10,*pending);
        if (read.observe(10,desired,2) || read.current(10,*pending)) return false;
        const auto queued=read.capture(10,desired,2);
        const auto now=read.observe(10,desired,2);
        if (!queued || !now || now->applied || now->beforeRead(frame,{3,2,1})) return false;
        const Position shifted{3,2,1};
        auto translated=now->restoreAt(frame,shifted,base);
        if (!translated || translated->origin!=shifted || translated->original!=base ||
            translated->position!=Position{11.5,7.25,13.75} || translated->offsets!=desired ||
            now->restoreAt(frame,shifted,shifted) || now->restoreAt(frame,shifted,{}) ||
            now->restoreAt(frame,{0x1p24,2,1},base) || now->restoreAt(*start,shifted,base)) return false;
        const auto immediate=now->beforeRead(frame,shifted,base);
        if (!immediate || immediate->position!=translated->position) return false;
        const auto restored=now->beforeRead(frame,base);
        if (!restored || restored->position!=start->position || !read.finish(10,*now) ||
            read.finish(10,*queued)) return false;
        read.retire(10,*queued);
        const auto moved=read.observe(10,desired,2);
        if (!moved || !moved->applied || moved->beforeRead(*restored,restored->position)) return false;
        const Position external{110,-45,61};
        const auto rebased=moved->beforeRead(*restored,external);
        if (!rebased || rebased->offsets!=desired || rebased->position!=external ||
            rebased->original!=base || edit(*rebased,external)!=desired) return false;
        auto edited=*restored;
        edited.offsets[0]=12;
        if (moved->beforeRead(edited,external)) return false;
        read.begin(false,10);
        if (read.observe(10,desired,2) || read.finish(10,*moved)) return false;
    }
    // The number dialog can finish before a pending capture restores
    // the other fields. Never use a stale panel or synthesize a reset.
    {
        Session early;
        early.begin(true,7);
        const auto queued=early.capture(7,desired,19);
        Panel changed{base,base,{1,8,3},{6,0,0},axes};
        if (!queued || !queued->pending || queued->beforeEdit(changed,base,base) ||
            queued->beforeEdit(changed,changed.position,changed.position) ||
            queued->beforeEdit(changed,base,{1,8,4}) || queued->beforeEdit(frame,base,base)) return false;
        const Position shifted{3,2,1};
        const auto translated=queued->beforeEdit(changed,shifted,changed.position,{},base);
        if (!translated || translated->offsets!=Position{6,-8.5,12.75} ||
            translated->position!=Position{11.5,8,13.75} || translated->original!=base ||
            queued->beforeEdit(changed,shifted,changed.position,{},shifted) ||
            queued->beforeEdit(changed,shifted,changed.position,{},{})) return false;
        auto zero=queued->beforeEdit(frame,base,base,0);
        if (!zero || zero->offsets!=Position{0,-8.5,12.75} || zero->position!=Position{9.5,2,15.75} ||
            queued->beforeEdit(frame,base,base,3) || queued->beforeEdit(changed,base,changed.position,1))
            return false;
        Panel crossed{base,{1,7,3},base,{-5,0,0},axes};
        const auto opposite=queued->beforeEdit(crossed,crossed.origin,base,0);
        if (queued->beforeEdit(crossed,crossed.origin,base) || !opposite ||
            opposite->offsets!=Position{-5,-8.5,12.75}) return false;
        auto result=queued->beforeEdit(changed,base,changed.position);
        if (!result || result->offsets!=Position{6,-8.5,12.75} ||
            result->position!=Position{9.5,8,15.75}) return false;
        Position remembered=desired;
        if (!early.remember(7,remembered,result->offsets,19) || early.finish(7,*queued)) return false;
        const auto observed=early.observe(7,remembered,19);
        if (!observed || observed->pending || observed->beforeEdit(changed,base,changed.position)) return false;
        auto recapture=early.capture(7,remembered,19);
        if (!recapture || !recapture->pending || !recapture->applied) return false;
        auto old=result->position;
        changed={base,old,{old[0],old[1],old[2]+4.5},{0,0,4.5},axes};
        result=recapture->beforeEdit(changed,old,changed.position);
        if (!result || result->position!=Position{9.5,8,7.5} || result->offsets!=Position{6,-8.5,4.5} ||
            result->origin!=base) return false;
        early.retire(7,*recapture);
        const auto retired=early.observe(7,remembered,19);
        if (!retired || retired->pending || retired->beforeEdit(changed,old,changed.position)) return false;
        changed.position[1]+=3;
        changed.offsets[0]=3;
        if (recapture->beforeEdit(changed,old,changed.position)) return false;
    }
    // Repeated reopen and movement commands cannot compound an offset.
    for (int i=0;i<4096;++i) {
        auto current=start->position;
        current[0]+=i%3;
        auto request=session.capture(1,saved);
        frame.origin=frame.position=current;
        if (!request || !request->applied) return false;
        const auto next=request->restore(frame);
        if (!next || next->position!=current || next->offsets!=desired ||
            edit(*next,current)!=desired || !session.finish(1,*request)) return false;
    }
    // Returning to the unshifted camera can leave nonzero numbers relative
    // to a rebased view. Reset must still clear them in this case.
    const auto neutral=session.capture(1,saved);
    if (!neutral) return false;
    const auto centered=neutral->restore({base,base,base,{},axes});
    if (!centered || edit(*centered,base)!=Position{} || edit(*centered,base,true)!=desired) return false;
    const auto late=session.capture(1,saved);
    if (!late || session.remember(1,saved,{0,0,-1001}) || session.remember(2,saved,{}) ||
        saved!=desired || !session.remember(1,saved,{}) || session.finish(1,*late) ||
        saved!=Position{} || session.capture(1,saved)) return false;
    if (!session.remember(1,saved,desired)) return false;
    const auto closing=session.capture(1,saved);
    session.begin(false,1);
    if (!closing || session.finish(1,*closing) || session.capture(1,saved) ||
        session.remember(1,saved,{})) return false;
    session.begin(true,2);
    if (session.finish(2,*closing) || session.capture(1,saved)) return false;
    auto reopened=session.capture(2,saved);
    if (!reopened || reopened->applied || reopened->restore(*start)) return false;
    frame.origin=frame.position=Position{0x1p24,0,0};
    if (reopened->restore(frame)) return false;
    frame.origin=frame.position=base;
    frame.axes[0]=std::numeric_limits<double>::quiet_NaN();
    if (reopened->restore(frame) || edit(frame,base)) return false;
    frame.axes=axes;
    frame.offsets={1,0,0};
    return !reopened->restore(frame) && !edit(frame,frame.position);
}
} // namespace

int main()
{
    if (!editorView()) {
        std::cerr<<"Invalid Camera tab lifecycle, transform or saved offsets\n";
        return 1;
    }
    constexpr auto nan = std::numeric_limits<double>::quiet_NaN();
    constexpr auto inf = std::numeric_limits<double>::infinity();
    if (!orm::validPosition({-150000, 12.5, 88}) ||
        orm::validPosition({0, nan, 0}) || orm::validPosition({0, 0, inf}) ||
        orm::validPosition({-1e100, 0, 0})) {
        std::cerr << "Invalid camera coordinate handling\n";
        return 1;
    }

    orm::Position camera{10, 11, 12};
    if (!orm::applyPosition(camera, {std::nullopt, 0.0, std::nullopt}) ||
        camera != orm::Position{10, 0, 12} ||
        !orm::applyPosition(camera, {-3.5, std::nullopt, 4.0}) ||
        !orm::applyPosition(camera, {}) ||
        orm::applyPosition(camera, {9.0, nan, 7.0}) ||
        orm::applyPosition(camera, {std::nullopt, 0.0, -1e100}) ||
        camera != orm::Position{-3.5, 0, 4}) {
        std::cerr << "Camera patch did not retain omitted axes or reject invalid input atomically\n";
        return 1;
    }

    // Camera.as rotates each pair of columns from the initial node transform.
    for (int degrees = -180; degrees <= 180; ++degrees) {
        const double angle = degrees * std::acos(-1.0) / 180.0;
        const float c = static_cast<float>(std::cos(angle));
        const float s = static_cast<float>(std::sin(angle));
        if (!orm::validRotation({c, s, 0, -s, c, 0, 0, 0, 1})) {
            std::cerr << "Rejected valid player yaw " << degrees << '\n';
            return 1;
        }
    }
    if (orm::validRotation({}) ||
        orm::validRotation({1, 0, 0, 0, -1, 0, 0, 0, 1}) ||
        orm::validRotation({1, 0, 0, 0, 1, 0, 0, 0, 2}) ||
        orm::validRotation({1, 0, 0, 0, 1, 0, 1, 0, 0}) ||
        orm::validRotation({1, 0, 0, 0, 1, 0, 0, nan, 1})) {
        std::cerr << "Accepted an invalid rotation\n";
        return 1;
    }
    return 0;
}
