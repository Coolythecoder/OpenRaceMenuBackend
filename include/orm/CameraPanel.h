// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "orm/Camera.h"

namespace orm::camera {

// A borrowed view of the current OpenRaceMenu movie. Never keep GFx handles
// in a queued closure. Resolve all of them again on the UI thread.
template<class Value>
struct PanelAccess {
    Value camera,position,origin,offsets;
    Panel frame{};

    static bool active(const Value& owner)
    {
        Value mode,disposed;
        if (!owner.IsObject() || !owner.GetMember("mode",&mode) || !mode.IsNumber() ||
            mode.GetNumber()!=2) return false;
        // Menu.dispose sets this flag before Camera.restore. Only a reset
        // requested in the live panel should clear a saved view.
        return !owner.GetMember("disposed",&disposed) || disposed.IsUndefined() ||
            (disposed.IsBool() && !disposed.GetBool());
    }

    // Camera.capture assigns position before GetRaceSexCameraRot. setValue
    // replaces that object even when returning to the original coordinates.
    // Reset keeps it. handleKey sends the last read object back directly.
    // These two references belong to the movie and never cross into a task.
    static bool noteCapture(Value& camera,const Request* request)
    {
        Value captured;
        const auto serial=request && request->pending && request->serial < (1ULL<<53) ?
            static_cast<double>(request->serial) : 0.0;
        return camera.GetMember("position",&captured) && captured.IsObject() && !captured.IsArray() &&
            camera.SetMember("_ormViewPosition",captured) && camera.SetMember("_ormViewSerial",Value{serial});
    }

    static bool noteRead(Value& camera,const Value& input)
    {
        return input.IsObject() && !input.IsArray() && camera.SetMember("_ormViewRead",input);
    }

    [[nodiscard]] bool fromRead(const Value& input) const
    {
        Value last;
        return camera.GetMember("_ormViewRead",&last) && last.IsObject() && last==input;
    }

    [[nodiscard]] bool newPosition() const
    {
        Value last;
        return camera.GetMember("_ormViewPosition",&last) && last.IsObject() &&
            !last.IsArray() && !(last==position);
    }
    // A number submission replaces the captured object. A queued restore
    // or a camera read must still point at that very object. The saved
    // coordinates must also match the panel's independent pan origin.
    [[nodiscard]] std::optional<Position> captureOrigin(const Request& request,bool editing) const
    {
        Value serial,last;
        Position result{};
        if (!request.pending || !camera.GetMember("_ormViewSerial",&serial) || !serial.IsNumber() ||
            serial.GetNumber()!=static_cast<double>(request.serial) ||
            !point("_ormViewPosition",last,result) || (last==position)==editing ||
            result!=frame.origin) return {};
        return result;
    }

    [[nodiscard]] std::optional<std::size_t> enteredAxis(const Request& request) const
    {
        if (!request.pending || (frame.offsets!=Position{} && frame.position!=frame.original)) return {};
        Value serial,selected;
        if (!camera.GetMember("_ormViewSerial",&serial) || !serial.IsNumber() ||
            serial.GetNumber()!=static_cast<double>(request.serial) || !newPosition() ||
            !camera.GetMember("selected",&selected) || !selected.IsNumber()) return {};
        for (std::size_t i=0;i<frame.offsets.size();++i)
            if (selected.GetNumber()==static_cast<double>(i)) return i;
        return {};
    }

    bool read(const Value& owner)
    {
        Value original,axes;
        if (!active(owner) || !owner.GetMember("camera",&camera) || !camera.IsObject() ||
            !point("original",original,frame.original) || !point("position",position,frame.position) ||
            !point("panOrigin",origin,frame.origin) || !point("offsets",offsets,frame.offsets) ||
            !camera.GetMember("axes",&axes) || !axes.IsArray() || axes.GetArraySize()!=frame.axes.size())
            return false;
        for (std::uint32_t i=0;i<frame.axes.size();++i) {
            Value part;
            if (!axes.GetElement(i,&part) || !part.IsNumber()) return false;
            frame.axes[i]=part.GetNumber();
        }
        return true;
    }

    // Camera.zoom compares with exact equality. Keep the panel's cached
    // position at the node's float precision, while retaining the original
    // double offsets and pan origin for subsequent numeric edits.
    static Position rendered(Position p)
    {
        for (auto& n:p) n=static_cast<float>(n);
        return p;
    }

    template<class MakePoint>
    bool align(MakePoint make)
    {
        const auto actual=rendered(frame.position);
        if (actual==frame.position) return camera.SetMember("_ormViewPosition",position);
        Value replacement;
        return make(replacement,actual) && camera.SetMember("position",replacement) &&
            camera.SetMember("_ormViewPosition",replacement);
    }

    // Replace the three values only after building complete objects. The
    // original camera and rotation must survive unchanged for menu teardown.
    template<class MakePoint>
    bool apply(const Panel& next,MakePoint make)
    {
        Value pos,pan,values;
        if (!make(pos,rendered(next.position)) || !make(pan,next.origin) || !make(values,next.offsets))
            return false;
        if (!camera.SetMember("position",pos)) return false;
        if (camera.SetMember("panOrigin",pan)) {
            if (camera.SetMember("offsets",values)) {
                if (camera.SetMember("_ormViewPosition",pos)) return true;
                camera.SetMember("offsets",offsets);
            }
            camera.SetMember("panOrigin",origin);
        }
        camera.SetMember("position",position);
        return false;
    }

private:
    bool point(const char* name,Value& obj,Position& out) const
    {
        if (!camera.GetMember(name,&obj) || !obj.IsObject() || obj.IsArray()) return false;
        constexpr const char* keys[]{"x","y","z"};
        for (std::size_t i=0;i<out.size();++i) {
            Value part;
            if (!obj.GetMember(keys[i],&part) || !part.IsNumber()) return false;
            out[i]=part.GetNumber();
        }
        return true;
    }
};

} // namespace orm::camera
