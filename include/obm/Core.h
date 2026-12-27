// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <shared_mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace orm::cosave {class Transaction;}

namespace obm {
using Bytes = std::vector<std::uint8_t>;
using FormID = std::uint32_t;
struct Error : std::runtime_error { using runtime_error::runtime_error; };
struct Vec3 { float x{}, y{}, z{}; };
struct Vec2 { float u{}, v{}; };
struct Delta { std::uint16_t index{}; Vec3 value{}; };
struct UVDelta { std::uint16_t index{}; Vec2 value{}; };
// Native string names are interned case-insensitively. Preserve the spelling
// supplied by the first writer when visiting keys and serializing a snapshot.
struct NameLess {
    using is_transparent=void;
    bool operator()(std::string_view a,std::string_view b) const noexcept;
};
struct NameEqual {
    using is_transparent=void;
    bool operator()(std::string_view a,std::string_view b) const noexcept;
};
struct NameHash {
    using is_transparent=void;
    std::size_t operator()(std::string_view name) const noexcept;
};
struct Shape {
    std::map<std::string, std::vector<Delta>, NameLess> position;
    std::map<std::string, std::vector<UVDelta>, NameLess> uv;
};
struct TriFile {
    std::map<std::string, Shape, std::less<>> shapes;
    std::size_t sourceBytes{};
};
struct Limits {
    static constexpr std::size_t fileBytes = 128u * 1024u * 1024u;
    static constexpr std::size_t decodedDeltas = 4u * 1024u * 1024u;
    static constexpr std::size_t shapes = 4096;
    static constexpr std::size_t morphsPerShape = 8192;
    static constexpr std::size_t totalMorphs = 65536;
    static constexpr std::size_t actors = 131072;
    static constexpr std::size_t storedValues = 1048576;
    static constexpr std::size_t stringBytes = 255;
};
// Packed BodySlide body TRI uses bytes P I R T; legacy position-only body TRI uses 0 I R T.
// Legacy 32-bit indices must fit the supported 16-bit mesh range. Face/BE TRI is rejected.
TriFile readTri(std::span<const std::uint8_t> bytes);
// Exact names take precedence over an unambiguous ASCII case match. Only a
// geometry attachment root may fall back to a single, renamed TRI shape.
// The returned pointer borrows from file; deformation still validates its deltas.
const Shape* selectShape(const TriFile& file, std::string_view runtimeName, bool isGeometryRoot) noexcept;
std::string normalizeTriPath(std::string_view path);
float halfToFloat(std::uint16_t h) noexcept;
std::uint16_t floatToHalf(float value);

using Values = std::map<std::string, float, NameLess>;
// SKEE combines keys in hash-table traversal order. The wire order is
// insertion order so that rebuilding the table reproduces that traversal.
class Keys {
    using Table=std::unordered_map<std::string,float,NameHash,NameEqual>;
    Table weights_;
    struct Member {
        std::string key,original;
        bool operator==(const Member&) const=default;
    };
    std::vector<Member> inserted_;
public:
    Keys()=default;
    Keys(const Keys& other);
    Keys(Keys&&)=default;
    Keys& operator=(const Keys& other);
    Keys& operator=(Keys&&)=default;
    Keys(std::initializer_list<Table::value_type> values);
    std::pair<Table::iterator,bool> emplace(const std::string& key,float value,std::string_view original={});
    void erase(Table::iterator pos);
    bool operator==(const Keys&) const=default;
    float at(const std::string& key) const {return weights_.at(key);}
    float& operator[](const std::string& key) {return emplace(key,0).first->second;}
    auto find(std::string_view key) {return weights_.find(key);}
    auto find(std::string_view key) const {return weights_.find(key);}
    bool contains(std::string_view key) const {return weights_.contains(key);}
    bool empty() const {return weights_.empty();}
    std::size_t size() const {return weights_.size();}
    auto begin() const {return weights_.begin();}
    auto end() const {return weights_.end();}
    template<class F> void inOrder(F&& visit) const {
        for (const auto& item:inserted_) visit(item.key,weights_.at(item.key));
    }
    template<class F> void forSave(const std::string& name,F&& visit) const {
        for (const auto& item:inserted_)
            visit(item.original.empty()?name:item.original,item.key,weights_.at(item.key));
    }
};
using Morphs = std::map<std::string, Keys, NameLess>;
struct Snapshot { Morphs morphs; std::uint64_t revision{}; };
struct Combined {
    FormID actor{};
    std::uint64_t revision{};
    Values weights;
};
struct Entry { FormID actor{}; std::string morph; std::string key; float value{}; };
// A cleared morph name remains visible to native visitors without a value
// or an owner. Its presence is distinct from an OBody zero-valued key.
struct EmptyName {
    FormID actor{};
    std::string morph;
    bool operator==(const EmptyName&) const = default;
};
// OBM1 and BNAM are separate length-limited records. Headers are counted
// even for an empty record, so these sizes can be compared to the encoders.
struct BodyUsage {
    static constexpr std::size_t bodyHeader=12, namesHeader=4;
    std::size_t values{},bodyBytes{bodyHeader},nameBytes{namesHeader};
    bool operator==(const BodyUsage&) const=default;
};
struct BodyCounts {
    std::size_t actors{},strings{},stringBytes{};
    BodyUsage usage;
};

enum class Merge : std::uint8_t { add, average, legacy };

// Presence and numeric value are deliberately separate: SetMorph(..., 0)
// leaves the key present, as OBody's processed/blacklist/refit checks require.
class Store {
public:
    bool set(FormID actor, std::string_view morph, std::string_view key, float value);
    // Commit the selected BodyGen rows as one update. An automatic assignment
    // must lose to any intervening key, including a zero-valued marker.
    bool applyKey(FormID actor, const std::string& key, const Values& rows, bool onlyIfEmpty);
    float get(FormID actor, std::string_view morph, std::string_view key) const;
    bool has(FormID actor, std::string_view morph, std::string_view key) const;
    bool hasKey(FormID actor, std::string_view key) const;
    bool contains(FormID actor) const;
    bool hasName(FormID actor, std::string_view name, bool includeEmpty=false) const;
    void setMerge(Merge mode);
    float total(FormID actor, std::string_view name) const;
    // Reuse the previous combined weights when the actor's revision is unchanged.
    bool combine(FormID actor, Combined& cached) const;
    void clearMorph(FormID actor, std::string_view morph, std::string_view key);
    void clearName(FormID actor, std::string_view morph);
    BodyUsage usage() const;
    BodyCounts counts(bool includeStrings=false) const;
    // Check the exact merged projection without holding a lock across game
    // callbacks. replaceActor repeats the check under the writer lock.
    void checkActor(FormID actor,Morphs morphs,bool keepOtherKeys=false) const;
    void replaceActor(FormID actor, Morphs morphs, bool keepOtherKeys = false);
    void clearKey(FormID actor, std::string_view key);
    void erase(FormID actor);
    void clear();
    Snapshot snapshot(FormID actor, bool includeEmpty=false) const;
    // One canonical name per actor/morph followed by its owners in the
    // same traversal used by total(). No lock survives a client callback.
    std::vector<std::string> strings() const;
    std::vector<FormID> actors() const;
    // At most one cycle, starting immediately after the given ID. No iterator
    // survives the lock. A deleted cursor resumes at its next surviving ID.
    std::size_t window(FormID after,std::span<FormID> ids) const;
    std::vector<Entry> entries(std::vector<EmptyName>* empty=nullptr) const;
    void replace(const std::vector<Entry>& entries, std::span<const EmptyName> empty={}); // transactional, rejects duplicate triples
    static Values sum(const Snapshot& state, Merge mode=Merge::add);
private:
    friend class orm::cosave::Transaction;
    mutable std::shared_mutex mutex_;
    std::map<FormID, Snapshot> actors_;
    std::uint64_t revision_{1};
    BodyUsage usage_;
    BodyUsage projectActor(FormID actor,Morphs& morphs,bool keepOtherKeys) const;
    Merge merge_{Merge::add};
};
Bytes encodeEmptyNames(std::span<const EmptyName> empty);
std::vector<EmptyName> decodeEmptyNames(std::span<const std::uint8_t> bytes);
Bytes encodeState(const std::vector<Entry>& entries);
std::vector<Entry> decodeState(std::span<const std::uint8_t> bytes);

struct Layout {
    std::uint32_t vertices{};
    std::uint32_t stride{};
    std::uint32_t positionOffset{};
    bool fullPrecision{true};
    bool hasUV{};
    std::uint32_t uvOffset{}; // two IEEE binary16 values
};
// Non-dynamic SSE/AE skin streams use float32 positions even with VF_FULLPREC clear.
// The descriptor still controls stride and binary16 UV placement.
Layout skyrimSELayout(std::uint64_t vertexDescriptor, std::uint32_t vertices);
Bytes blendWeight(std::span<const std::uint8_t> low, std::span<const std::uint8_t> high,
    Layout layout, float weight);
struct Applied {
    Bytes bytes;
    std::size_t matchedMorphs{};
    std::size_t changedVertices{}; // number of applied sparse entries, not unique indices
};
bool affects(const Shape& shape,const Values& weights);
// Always computes baseline + sum(weight * delta), never current + delta.
// All input validation is performed on private bytes before the caller publishes them.
Applied deform(std::span<const std::uint8_t> baseline, const Layout& layout,
               const Shape& shape, const Values& weights, bool parallel = false);
}
