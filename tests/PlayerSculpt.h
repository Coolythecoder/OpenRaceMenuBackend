// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ReplayInput.h"
#include "orm/Face.h"
#include "orm/Restore.h"
#include <utility>

namespace test_support {
struct PlayerSculpt {
    orm::AppearanceData look;
    std::string host;
};

// Read one player's selected layer through the same transactional ORMB
// reader as the DLL. No temporary JSON, plugin lookup, or scene mutation.
// Use the save's own form order. The optional host disambiguates parts.
inline PlayerSculpt playerSculpt(const ReplayInput& input,std::string_view sex,
                                std::string_view wanted={})
{
    using namespace orm;
    if (sex!="female" && sex!="male") throw std::invalid_argument("Expected female or male");
    std::vector<migration::Record> records;
    input.each([&](auto type,auto version,auto bytes) {
        records.push_back({type,version,bytes});
    },true);
    auto next=[&,i=std::size_t{}]() mutable -> std::optional<migration::Record> {
        if (i==records.size()) return {};
        return records[i++];
    };
    cosave::Transaction tx;
    if (!tx.backend(next,[](std::uint32_t id) {return id;}))
        throw std::invalid_argument("Missing backend records");
    obm::Store morphs;
    dyes::Store items{{}};
    attachments::Queue jobs;
    std::mutex mutex;
    cosave::Looks looks;
    cosave::Bases bases;
    cosave::Sources sources;
    Position offsets{};
    tx.publish({morphs,items,jobs,mutex,looks,bases,sources,offsets});
    auto player=looks.find({0x14,sex=="female"});
    if (player==looks.end() || bases.contains(0x14))
        throw std::invalid_argument("No player LOOK for this sex");
    auto& data=player->second;
    std::string host;
    for (const auto& [path,mesh]:data.sculpt) {
        if (mesh.offsets.empty() || (!wanted.empty() && face::pathKey(path)!=face::pathKey(wanted))) continue;
        if (!host.empty()) throw std::invalid_argument("Ambiguous Sculpt selection. Specify one TRI host");
        host=path;
    }
    if (host.empty()) throw std::invalid_argument("No saved player Sculpt offsets for that host");
    return {std::move(data),std::move(host)};
}
} // namespace test_support
