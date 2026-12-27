// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "orm/Face.h"
#include <cmath>
#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <stdexcept>
#include <vector>

namespace orm::face {

// A part can still be selected while RaceSexMenu replaces its shape.
// Preserve only the numeric history during that gap. Never retain a
// renderer buffer or borrow a baseline from another race, sex or host.
struct LayerOwner {
    std::uint32_t base{},race{},sex{};
    bool operator==(const LayerOwner&) const=default;
};

struct LayerFrame {
    using ID=std::uint32_t;
    LayerOwner owner;
    bool enumerated{};
    std::map<ID,std::string> expected;
    std::set<ID> painted;

    // Before any layer exists we cannot use suspended histories to
    // identify missing parts. Look only at the selected hosts.
    template<class Available,class Load>
    bool pending(const AppearanceData& data,const MorphValues& targets,const Catalog& catalog,
                 Available available,Load load) const
    {
        if (targets.empty() && data.sculpt.empty()) return false;
        if (!enumerated) return true;
        for (const auto& [part,host]:expected) {
            if (host.empty() || available(part)) continue;
            if (findSculpt(data,host)) return true;
            if (targets.empty()) continue;
            // Check the same extension paths and normalized target names
            // as the application pass. A missing unrelated part must not
            // keep the editor polling for an unselected preset.
            const auto contributes=[&](const std::string& path) {
                const auto model=load(path);
                if (!model) return false;
                for (const auto& [name,value]:targets) {
                    if (value!=0 && std::abs(value)<=100 && model->shapes.contains(name)) return true;
                }
                return false;
            };
            for (const auto& path:catalog.extensions(host)) if (contributes(path)) return true;
            if (contributes(pathKey(host))) return true;
        }
        return false;
    }

    // Call before applying a layer to an available shape.
    template<class Record>
    void bind(Record& record,const std::string& host) const
    {
        if (record.owner!=owner || record.host!=host) {
            record.detach();
            record.original.clear();
            record.result.clear();
            record.owner=owner;
            record.host=host;
        }
    }

    template<class Map>
    std::size_t finish(Map& records) const
    {
        std::size_t suspended{};
        for (auto it=records.begin();it!=records.end();) {
            auto& [id,record]=*it;
            if (painted.contains(id)) {
                ++it;
                continue;
            }
            const auto part=expected.find(id);
            const bool missing=part==expected.end();
            record.detach();
            if (record.owner!=owner || record.original.empty() ||
                (missing ? enumerated : part->second!=record.host)) {
                it=records.erase(it);
            } else {
                ++suspended;
                ++it;
            }
        }
        return suspended;
    }
};

struct LayerResult {
    bool changed{};
    std::size_t inherited{};
};

// FaceGen may either copy an already edited FOD into a new shape or build
// an unmodified array. Recognize an exact copy vertex by vertex. Carry over
// the old baseline only for a point we demonstrably changed ourselves.
template<class Point>
LayerResult applyLayer(std::span<Point> live,std::vector<Point>& base,
    std::vector<Point>& last,std::span<const Vec3> offset,bool replacement)
{
    if (offset.size()!=live.size()) throw std::invalid_argument("Wrong face layer size");
    const bool tracked=base.size()==live.size() && last.size()==live.size();
    if (!tracked) {
        base.assign(live.begin(),live.end());
        last=base;
    }
    LayerResult report;
    for (std::size_t i=0;i<live.size();++i) {
        auto& initial=base[i];
        const auto& point=live[i];
        const auto& prior=last[i];
        if (replacement) {
            if (point==prior && prior!=initial) ++report.inherited;
            else initial=point;
        } else if (point!=prior && point!=initial) {
            // Ordinary vanilla slider changes are additive on the same
            // array. An explicit return to the baseline needs no subtraction.
            initial.x+=point.x-prior.x;
            initial.y+=point.y-prior.y;
            initial.z+=point.z-prior.z;
        }
        const auto& d=offset[i];
        const Point next{initial.x+d.x,initial.y+d.y,initial.z+d.z};
        report.changed|=point!=next;
        live[i]=last[i]=next;
    }
    return report;
}
} // namespace orm::face
