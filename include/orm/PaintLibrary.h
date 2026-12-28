// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "orm/Client.h"

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace orm::paints {

// A session's actual registrations, separate from the editor's material
// selection cache. No game objects or third-party pointers are retained.
class Library final : public api::PaintCatalog {
public:
    using RequestFn=bool (*)(std::uint32_t ticket);
    explicit Library(RequestFn request): request_(request) {}
    std::uint32_t GetVersion() noexcept override {return 1;}
    void Revert() noexcept override;
    bool Request() noexcept override;
    std::uint32_t Revision() noexcept override;
    bool Visit(void*,Visitor) noexcept override;

    std::size_t record(std::uint32_t source,unsigned region,
        std::span<const std::string_view> rows,std::uint32_t ticket);
    bool tint(std::uint32_t race,unsigned sex,unsigned kind,unsigned index,std::string_view texture);
    std::vector<std::string> page(unsigned kind,std::size_t offset) const;

private:
    struct Row {
        std::uint32_t kind,source;
        std::int32_t sex,index;
        std::string name,textures;
    };
    using Entry=std::shared_ptr<const Row>;
    using Key=std::tuple<std::uint32_t,std::uint32_t,std::int32_t,std::int32_t,std::string>;
    bool insert(Row row);
    void changed() noexcept;

    RequestFn request_;
    mutable std::mutex mutex_;
    std::uint32_t revision_{1},ticket_{1};
    bool requested_{};
    std::size_t bytes_{};
    std::map<Key,Entry> rows_;
    struct Pages {
        std::set<std::string> seen;
        std::vector<Entry> unique;
    };
    std::map<unsigned,Pages> pages_;
};

} // namespace orm::paints
