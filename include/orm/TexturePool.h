#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace orm::dyes {

enum class TextureUse { client, editor, loading };

// The caller holds the cache lock only while looking up or publishing a
// texture. A release transfers references to the caller for destruction on
// the game thread. Loading a file and disposing a renderer object can reenter.
template<class Texture>
class TexturePool {
public:
    using Table = std::map<std::string, Texture>;
    using Ticket = std::uint64_t;
    static constexpr std::size_t byteLimit = 256u * 1024u * 1024u;
    static constexpr std::size_t entryLimit = 128;

    [[nodiscard]] Texture lookup(const std::string& path, Ticket& ticket) const
    {
        ticket = active() ? generation_ : 0;
        const auto it = entries_.find(path);
        return it == entries_.end() ? Texture{} : it->second;
    }

    bool publish(Ticket ticket, const std::string& path, const Texture& value, std::size_t bytes)
    {
        if (!ticket || ticket != generation_ || !active() || !value || !bytes ||
            bytes > byteLimit - bytes_ || entries_.size() >= entryLimit) return false;
        if (!entries_.try_emplace(path, value).second) return false;
        bytes_ += bytes;
        return true;
    }

    // Native and Papyrus requests share one explicit switch. Menu and load
    // transitions each have their own idempotent hold.
    [[nodiscard]] std::optional<Table> set(TextureUse owner, bool enabled)
    {
        switch (owner) {
        case TextureUse::client: client_ = enabled; break;
        case TextureUse::editor: editor_ = enabled; break;
        case TextureUse::loading: loading_ = enabled; break;
        }
        if (active()) return std::nullopt;
        return clear();
    }

    [[nodiscard]] Table revert()
    {
        // SKSE can call Revert between PreLoadGame and PostLoadGame.
        client_ = editor_ = false;
        return clear();
    }

    [[nodiscard]] bool active() const { return client_ || editor_ || loading_; }
    [[nodiscard]] std::size_t bytes() const { return bytes_; }
private:
    Table clear()
    {
        Table retired;
        ++generation_;
        bytes_ = 0;
        retired.swap(entries_);
        return retired;
    }
    Table entries_;
    std::size_t bytes_{};
    Ticket generation_{1};
    bool client_{}, editor_{}, loading_{};
};

} // namespace orm::dyes
