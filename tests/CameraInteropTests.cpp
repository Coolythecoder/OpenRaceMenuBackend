// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/CameraPanel.h"
#include "orm/Restore.h"
#include "MovieValue.h"
#include <iostream>

namespace {
using Json=nlohmann::json;

using orm::testing::Value;
Json replay(const Json& row)
{
    using namespace orm;
    camera::PanelAccess<Value> access;
    if (!access.read(Value{row.at("owner")})) return nullptr;
    const auto point=[](Value& out,const Position& p) {
        out.data={{"x",p[0]},{"y",p[1]},{"z",p[2]}};
        return true;
    };
    const auto capture=[&](const camera::Request* ticket) {
        // Fault injection targets the later panel update. Establish the
        // previously captured point first, as the real movie already did.
        const auto reject=access.camera.data.value("reject","");
        access.camera.data.erase("reject");
        auto& value=access.camera.data.at("position");
        if (row.contains("captured")) value=row.at("captured");
        if (!row.value("samePosition",true)) value["oldObject"]=true;
        if (!access.noteCapture(access.camera,ticket)) throw std::runtime_error("Capture tracking failed");
        value=access.position.data;
        if (!reject.empty()) access.camera.data["reject"]=reject;
    };
    if (row.contains("request")) {
        const auto requested=row.at("request").get<Position>();
        // JSON loses object identity. Use the JS reference comparisons to
        // distinguish equal-valued objects in this adapter.
        Value argument;
        point(argument,requested);
        Value lastRead=argument;
        if (!row.value("fromRead",false)) lastRead.data["distinctRead"]=true;
        if (!access.noteRead(access.camera,lastRead)) throw std::runtime_error("Read tracking failed");
        if (access.fromRead(argument)) return nullptr;
        if (row.value("pending",false)) {
            camera::Session session;
            session.begin(true,1);
            Position saved=row.at("saved").get<Position>();
            if (row.at("applied").get<bool>() && !session.remember(1,saved,saved)) return nullptr;
            auto ticket=session.capture(1,saved);
            const auto before=row.at("current").get<Position>();
            if (!ticket) return nullptr;
            capture(&*ticket);
            auto stale=*ticket;
            ++stale.serial;
            if (access.enteredAxis(stale) || access.captureOrigin(stale,true))
                throw std::runtime_error("Stale camera capture");
            const auto axis=access.enteredAxis(*ticket);
            if (auto next=ticket->beforeEdit(access.frame,before,requested,axis,access.captureOrigin(*ticket,true))) {
                if (!access.apply(*next,point) || !session.remember(1,saved,next->offsets) ||
                    session.finish(1,*ticket)) return nullptr;
                return Json{{"offsets",cosave::decodeView(cosave::encodeView(saved))},
                            {"merged",access.camera.data}};
            }
            if (access.frame.origin!=before && access.newPosition()) return nullptr;
        } else capture(nullptr);
        const auto change=camera::edit(access.frame,requested,access.newPosition());
        if (!change) return nullptr;
        const auto result=cosave::decodeView(cosave::encodeView(*change));
        if (access.frame.position==requested && !access.align(point))
            throw std::runtime_error("Camera position synchronization failed");
        return Json{{"offsets",result},{"position",access.camera.data.at("position")}};
    }
    const auto saved=cosave::decodeView(cosave::encodeView(row.at("saved").get<Position>()));
    camera::Session session;
    session.begin(true,5);
    const auto ticket=session.capture(5,saved);
    if (!ticket) return nullptr;
    if (row.at("applied").get<bool>() && !session.finish(5,*ticket)) return nullptr;
    const auto request=session.capture(5,saved);
    if (!request) return nullptr;
    const auto observed=session.observe(5,saved,0);
    if (!observed) return nullptr;
    capture(&*request);
    const auto captured=access.captureOrigin(*request,false);
    const auto result=row.contains("read") ?
        observed->beforeRead(access.frame,row.at("read").get<Position>(),captured) :
        request->restoreAt(access.frame,row.value("queued",access.frame.position),captured);
    if (!result || !session.finish(5,*observed) || session.current(5,*request)) return nullptr;
    const auto before=access.camera.data;
    if (!access.apply(*result,point)) {
        if (access.camera.data!=before) throw std::runtime_error("Partial camera panel update");
        return nullptr;
    }
    return access.camera.data;
}
} // namespace

int main()
try {
    std::cout<<replay(Json::parse(std::cin)).dump()<<'\n';
    return 0;
} catch (const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
