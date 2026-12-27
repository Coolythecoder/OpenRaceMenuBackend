// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/FaceLayer.h"
#include "orm/FaceLoad.h"
#include <memory>

namespace face_test {

struct Record {
    orm::face::LayerOwner owner;
    std::string host;
    std::vector<orm::Vec3> original,result;
    std::shared_ptr<int> buffer;
    void detach() {buffer.reset();}
};

// Run on synthetic positions in the portable suite and real NIF points in
// the optional WARP replay. A temporarily missing part is still selected.
inline bool replay(const std::vector<orm::Vec3>& neutral,const std::vector<orm::Vec3>& offsets,
    unsigned cycles)
{
    using namespace orm;
    using namespace orm::face;
    if (neutral.empty() || neutral.size()!=offsets.size()) return false;
    std::map<std::uint32_t,Record> records;
    const LayerOwner owner{7,1234,1};
    constexpr auto id=222U;
    const std::string name="face.tri";
    auto expected=neutral;
    std::size_t distinct{};
    for (std::size_t i=0;i<neutral.size();++i) {
        const auto& d=offsets[i];
        expected[i]={neutral[i].x+d.x,neutral[i].y+d.y,neutral[i].z+d.z};
        distinct+=expected[i]!=neutral[i];
    }
    if (!distinct) return false;
    auto live=neutral;
    for (unsigned i=0;i<cycles;++i) {
        LayerFrame ready;
        ready.owner=owner;
        ready.enumerated=true;
        ready.expected[id]=name;
        auto& record=records[id];
        ready.bind(record,name);
        const auto inherited=i && i%3!=2;
        if (!inherited) live=neutral;
        const auto result=applyLayer(std::span{live},record.original,record.result,offsets,true);
        if (live!=expected || record.original!=neutral || result.inherited!=(inherited ? distinct : 0)) return false;
        record.buffer=std::make_shared<int>(123);
        std::weak_ptr<int> borrowed=record.buffer;
        ready.painted.insert(id);
        if (ready.finish(records) || borrowed.expired() || !records.contains(id)) return false;

        LayerFrame gap;
        gap.owner=owner;
        if (i%2) {gap.enumerated=true;gap.expected[id]=name;}
        if (gap.finish(records)!=1 || !borrowed.expired() || !records.contains(id)) return false;
        if (gap.finish(records)!=1 || records.at(id).original!=neutral || records.at(id).result!=expected) return false;
    }
    LayerFrame same;
    same.owner=owner;
    same.enumerated=true;
    same.expected[id]=name;
    for (unsigned i=0;i<5;++i) {
        auto changed=same;
        if (i==0) ++changed.owner.race;
        if (i==1) ++changed.owner.base;
        if (i==2) changed.owner.sex=0;
        if (i==3) changed.expected[id]="new.tri";
        if (i==4) changed.expected.clear();
        auto stale=records;
        if (changed.finish(stale) || !stale.empty()) return false;
        if (i==4) continue;
        auto obsolete=records.at(id);
        changed.bind(obsolete,changed.expected.at(id));
        if (!obsolete.original.empty() || !obsolete.result.empty()) return false;
    }
    // A changed preset may also arrive while the head is hidden. Remove
    // only the old layer from the returning copied buffer.
    auto& record=records.at(id);
    live=expected;
    std::vector<Vec3> cleared(offsets.size());
    const auto removal=applyLayer(std::span{live},record.original,record.result,cleared,true);
    return removal.inherited==distinct && removal.changed && live==neutral;
}

// Recreate a dynamic head reset independently of the FaceGen source.
// The comparison reads XYZ, leaves the renderer's W data alone and
// never mistakes a facial expression for a return to neutral.
inline bool dynamicMesh(const std::vector<orm::Vec3>& base,const std::vector<orm::Vec3>& sculpted,
                        std::size_t edited)
{
    using namespace orm;
    using namespace orm::face;
    if (!edited || sculpted.size()!=base.size()) return false;
    std::vector<std::byte> stream(base.size()*16,std::byte{0xfe});
    auto put=[&](std::size_t i,const Vec3& v) {
        const float xyz[]{v.x,v.y,v.z};
        std::memcpy(stream.data()+i*16,xyz,sizeof(xyz));
    };
    auto probe=[&]{return checkMesh(std::span<const std::byte>{stream},base,sculpted);};
    for (std::size_t i=0;i<base.size();++i) put(i,base[i]);
    const auto raw=probe();
    if (!raw.reset() || raw.neutral!=edited || raw.matching || raw.other) return false;
    LoadReport report;
    report.ready=true;
    report.requested=report.matched=edited;
    report.mesh.observe(raw,true,false);
    if (report.complete() || report.mesh.failed!=1) return false;
    for (std::size_t i=0;i<base.size();++i) put(i,sculpted[i]);
    const auto corrected=probe();
    if (!corrected.exact() || corrected.matching!=edited || corrected.reset()) return false;
    report.mesh={};
    report.mesh.observe(corrected,true,true);
    if (!report.complete() || report.mesh.repairs!=1) return false;
    for (std::size_t i=0;i<base.size();++i) {
        if (base[i]==sculpted[i]) continue;
        put(i,base[i]);
        if (!probe().reset() || probe().neutral!=1) return false;
        auto animated=sculpted[i];
        animated.x+=32.0F;
        put(i,animated);
        if (probe().reset() || probe().other!=1) return false;
        report.mesh.observe(probe(),false,false);
        if (!report.complete()) return false;
        break;
    }
    stream.pop_back();
    report.mesh.observe(probe(),false,false);
    return !report.complete() && report.mesh.missing==1 && !probe().available &&
        !checkMesh({},base,sculpted).available;
}

// Replay the production load gate on a missing, fresh, inherited and
// later regenerated third-person head. No keyboard or editor is involved.
inline bool load(const std::vector<orm::Vec3>& neutral,const std::vector<orm::Vec3>& offsets,
                 unsigned cycles)
{
    using namespace orm;
    using namespace orm::face;
    using namespace std::chrono_literals;
    const LayerOwner identity{7,1234,1};
    auto expected=neutral;
    std::size_t count{};
    for (std::size_t i=0;i<neutral.size();++i) {
        const auto& d=offsets[i];
        expected[i]={neutral[i].x+d.x,neutral[i].y+d.y,neutral[i].z+d.z};
        count+=d!=Vec3{};
    }
    if (!count || neutral==expected || !dynamicMesh(neutral,expected,count)) return false;
    LoadWatch watch;
    for (unsigned cycle=0;cycle<cycles;++cycle) {
        const auto world=cycle+100U;
        const auto revision=cycle+20U;
        watch.begin(world,revision,2);
        if (!watch.loadingClosed(world,revision) || watch.loadingClosed(world-1,revision) ||
            watch.loadingClosed(world,revision+1) || watch.transition(world,revision) || watch.current(world-1,revision) ||
            watch.current(world,revision+1)) return false;
        auto pass=watch.current(world,revision);
        if (!pass || !pass->first || watch.select(*pass,{7,1234,0}) ||
            watch.finish(*pass,{})!=250ms || watch.finish(*pass,{})!=0ms) return false;
        std::vector<Vec3> base,last,live=neutral;
        for (int i=0;i<6;++i) {
            pass=watch.current(world,revision);
            if (!pass || !watch.select(*pass,identity) || pass->first!=(i==0)) return false;
            if (i==2) live=neutral;
            const auto layer=applyLayer(std::span{live},base,last,offsets,i<=2);
            if (live!=expected || base!=neutral || (i==1 && !layer.inherited)) return false;
            LoadReport report;
            report.ready=true;
            report.parts=1;
            report.requested=report.matched=count;
            report.changed=layer.changed;
            report.rebuilt=i<=2;
            report.inherited=layer.inherited;
            const auto delay=watch.finish(*pass,report);
            if (delay!=(i<3 ? 125ms : i==3 ? 500ms : i==4 ? 1500ms : 0ms)) return false;
        }
        if (watch.current(world,revision) || watch.transition(world,revision+1) ||
            !watch.transition(world,revision) || watch.transition(world,revision)) return false;
        pass=watch.current(world,revision);
        if (!pass || pass->first || watch.select(*pass,{7,4567,1}) ||
            watch.transition(world,revision)) return false;
        watch.begin(world,revision,2);
        for (unsigned i=1;i<=LoadWatch::limit;++i) {
            pass=watch.current(world,revision);
            if (!pass || !watch.select(*pass,identity)) return false;
            LoadReport wrongHost;
            wrongHost.ready=true;
            wrongHost.requested=count;
            if (wrongHost.complete() || watch.finish(*pass,wrongHost)!=(i==LoadWatch::limit ? 0ms : 250ms))
                return false;
        }
        if (watch.current(world,revision) || !watch.transition(world,revision)) return false;
        watch.cancel();
        if (watch.loadingClosed(world,revision) || watch.current(world,revision) || watch.transition(world,revision) ||
            watch.finish(*pass,{})!=0ms) return false;
    }
    return true;
}
} // namespace face_test
