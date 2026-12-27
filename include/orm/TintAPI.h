#pragma once

#include "orm/Dyes.h"
#include "orm/FaceAPI.h"

#include <array>
#include <memory>
#include <type_traits>
#include <unordered_map>

namespace orm::interop {

// MSVC x64 release layouts passed across the extra TintMask v0 virtuals.
// The caller owns the shared pointers. Only unmodified copies of the values
// are read while holding the client's lock.
struct TintAttributes {
    using String = std::shared_ptr<FixedString>;
    struct Group {
        std::map<std::int32_t,String> paths;
        std::map<std::int32_t,std::uint32_t> colors;
        std::map<std::int32_t,String> blends;
        std::map<std::int32_t,std::uint8_t> types;
    };
    std::mutex mutex;
    std::unordered_map<std::int32_t,Group> layers;
    std::unordered_map<String,String> properties;
};

struct TintLayerData {
    std::unordered_map<std::int32_t,FixedString> textures;
    std::unordered_map<std::int32_t,std::int32_t> colors;
    std::unordered_map<std::int32_t,float> alphas;
    std::unordered_map<std::int32_t,FixedString> blends;
    std::unordered_map<std::int32_t,std::uint8_t> types;
    std::unordered_multimap<std::int32_t,std::int32_t> slots;
};

dyes::Layers overrides(TintAttributes* attributes);
TintLayerData describe(const dyes::Masks& masks,std::int32_t texture);
std::uint32_t updateSlots(const dyes::Masks& masks,std::uint32_t flags);

// The native interface renders each source against the original texture.
// Their indices are local. In particular, XML mask 0 and MASKT[0] may
// describe completely different layers on the same diffuse texture.
struct TintSources {
    dyes::Masks embedded,xml;
    [[nodiscard]] dyes::Masks finalLayers() &&;
};
template<class Range,class Visit>
void visitTintSources(Range& meshes,std::uint32_t flags,Visit visit)
{
    for (auto pass:{&TintSources::embedded,&TintSources::xml}) {
        for (auto& entry:meshes) {
            const auto& layers=entry.sources.*pass;
            const auto slots=updateSlots(layers,flags);
            if (slots && !visit(entry,layers,slots)) return;
        }
    }
}
// A transparent layer can only restore a slot that was actually dyed.
constexpr std::uint32_t restoredSlots(std::uint32_t rendered,std::uint32_t requested,std::uint32_t next)
{
    return rendered & requested & ~next;
}
dyes::Masks updateLayers(const dyes::Masks& previous,const dyes::Masks& input,std::uint32_t slots);
// A slot is reusable only when every layer in that output is unchanged.
std::uint32_t matchingSlots(const dyes::Masks& before,const dyes::Masks& next);
struct TintPublication {
    std::uint32_t ready{},retained{};
    std::uint32_t active() const noexcept {return ready|retained;}
};

// A failed composition can keep the previous image. It must never cause a
// success callback for the rejected color. A removed slot is never copied.
template<class Copy,class Paint>
TintPublication publishSlots(std::uint32_t wanted,std::uint32_t previous,std::uint32_t unchanged,
    Copy copy,Paint paint)
{
    TintPublication result;
    for (int slot=0;slot<9;++slot) {
        const auto bit=1U<<slot;
        if (!(wanted&bit)) continue;
        const bool matching=(previous&unchanged&bit)!=0;
        if ((matching && copy(slot)) || paint(slot)) result.ready|=bit;
        else if ((previous&bit) && !matching && copy(slot)) result.retained|=bit;
    }
    return result;
}

// Use one instance on the game thread. A client can unequip the armor,
// replace an image or reenter ApplyMasks from inside a notification.
class TintNotifications {
public:
    template<class Read,class Notify>
    std::size_t send(const void* branch,std::uint32_t rendered,Read read,Notify notify)
    {
        if (!branch || !rendered || depth_==branches_.size()) return 0;
        for (std::size_t i=0;i<depth_;++i) if (branches_[i]==branch) return 0;
        branches_[depth_++]=branch;
        struct Pop {
            TintNotifications& stack;
            ~Pop() {stack.branches_[--stack.depth_]=nullptr;}
        } pop{*this};

        // Hold a reference to each result before the first external call.
        // A later result must still be the same object and source path.
        std::array<std::invoke_result_t<Read&,unsigned>,9> snapshot{};
        for (unsigned i=0;i<snapshot.size();++i)
            if (rendered&(1U<<i)) snapshot[i]=read(i);
        std::size_t delivered{};
        for (unsigned i=0;i<snapshot.size();++i) {
            if (!snapshot[i] || read(i)!=snapshot[i]) continue;
            notify(i,*snapshot[i]);
            ++delivered;
        }
        return delivered;
    }
private:
    std::array<const void*,16> branches_{};
    std::size_t depth_{};
};

bool updates(const dyes::Masks& masks,std::uint32_t flags);

}  // namespace orm::interop
