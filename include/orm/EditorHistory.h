// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace orm::editor {

struct Identity {
    std::uint32_t race{},sex{};
    bool operator==(const Identity&) const=default;
};

// Stable across changes to both regular and light plugin load indices.
std::string lookIdentity(std::string_view plugin,std::uint32_t race,std::uint32_t sex);

enum class Slot { a, b };
enum class Action { undo, redo, recover, recallA, recallB };

struct Status {
    std::size_t undo{},redo{};
    bool recovery{}; // A previous session's draft is awaiting an explicit decision.
    bool saved{};    // The current checkpoint has been published as the recovery file.
    bool blocked{};  // Disk access failed. In-memory history is still available.
    bool hasA{},hasB{};
};

struct Move {
    std::string json;
    bool fromLibrary() const noexcept {return imported_;}

private:
    friend class History;
    Action action_{};
    bool imported_{};
    std::uint64_t revision_{};
};

// One History per editor session, called on the owning thread. Capture the
// live player before prepare(). Apply the returned JSON through the ordinary
// validation path. Call commit() only when the application succeeded.
class History {
public:
    static constexpr std::size_t maxEntries=32;
    static constexpr std::size_t maxBytes=64*1024*1024;

    History()=default;
    History(const History&)=delete;
    History& operator=(const History&)=delete;

    void begin(const std::filesystem::path& gameRoot,Identity identity);
    Identity identity() const noexcept {return identity_;}
    Status status() const noexcept;
    bool checkpoint(std::string json); // The first capture is a read-only baseline.
    // Pin the current validated checkpoint independently of undo eviction.
    // These two references never enter the recovery file or the co-save.
    void remember(Slot slot);
    // Disk I/O is explicit. Loading fills just the chosen slot without
    // applying a preset, changing the undo cursor or writing a recovery.
    void loadLook(Slot slot,std::string json);
    const std::string& look(Slot slot) const;
    std::optional<Move> prepare(Action action);
    bool commit(const Move& move) noexcept;
    bool dismiss() noexcept;
    // Call only on an orderly close. Destruction does no filesystem work.
    bool finish() noexcept;

private:
    using Snapshot=std::shared_ptr<const std::string>;
    void append(Snapshot snapshot) noexcept;
    const Snapshot* target(Action action) const noexcept;
    bool publish(const Snapshot& snapshot) noexcept;

    std::filesystem::path root_;
    Identity identity_{};
    std::vector<Snapshot> entries_;
    std::size_t cursor_{},bytes_{};
    std::uint64_t revision_{},diskRevision_{};
    Snapshot disk_,a_,b_;
    bool importedA_{},importedB_{};
    bool pending_{},blocked_{};
};

} // namespace orm::editor
