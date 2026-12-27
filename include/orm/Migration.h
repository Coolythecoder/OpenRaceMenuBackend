#pragma once

#include "obm/Core.h"
#include "orm/AppearanceData.h"
#include "orm/Cosave.h"

#include <functional>
#include <span>

namespace orm::migration {

using ID = std::uint32_t;
inline constexpr ID provider = 0x534B4545; // SKEE
inline constexpr std::size_t maxRecord = 128 * 1024 * 1024;
inline constexpr std::size_t maxInput = 256 * 1024 * 1024;
inline constexpr std::size_t maxRecords = 1'048'576;
struct Record {
    ID type{},version{};
    std::span<const std::uint8_t> bytes;
};
// Each call may invalidate the preceding record. The reader owns its buffer.
using Next = std::function<std::optional<Record>()>;

struct Remap {
    std::function<ID(ID)> form;
    std::function<ID(std::uint64_t)> handle;
    std::function<std::string(ID)> identifier;
    bool playerFemale{};
};

struct Subject {
    ID id{};
    bool female{};
    auto operator<=>(const Subject&) const = default;
};

struct Diagnostics {
    std::size_t records{},skipped{},unresolved{},unknown{},skippedBlends{},skippedBodyValues{};
    std::size_t unsupported{},rejected{},missingItems{},missingNames{},discardedProperties{};
    ID lastType{},lastVersion{};
    [[nodiscard]] std::size_t imported() const noexcept
    {
        return rejected || unsupported || skipped>=records ? 0 : records-skipped;
    }
};

struct Snapshot : Diagnostics {
    std::vector<obm::Entry> body;
    std::vector<obm::EmptyName> emptyNames;
    std::map<Subject,AppearanceData> looks;
    std::optional<std::string> items;
};

// Parse and validate a whole original SKEE section before publishing anything.
// Caller-supplied resolvers translate saved IDs in the current load order.
Snapshot read(Next next,const Remap& remap,Diagnostics* report=nullptr);
// Read exactly one ACTM tree. The caller owns the string table and stream
// cursor. Do not consume the following actor's registration.
using LookupString=std::function<std::optional<std::string>(ID)>;
Snapshot readTransforms(Next next,const Remap& remap,LookupString lookup);

bool preferOriginal(bool backendHasRecords,bool originalHasRecords) noexcept;

// SKSE can invoke the two plugin callbacks in either order. A nonempty
// backend section is authoritative even if decoding it subsequently fails.
class LoadOrder {
public:
    void backend(bool hasRecords);
    void original(Snapshot snapshot);
    [[nodiscard]] bool wantsOriginal() const {return !own_ && !seenOriginal_;}
    std::optional<Snapshot> take(bool endOfLoad = false);
private:
    bool seenBackend_{},own_{},seenOriginal_{};
    std::optional<Snapshot> pending_;
};

}  // namespace orm::migration
