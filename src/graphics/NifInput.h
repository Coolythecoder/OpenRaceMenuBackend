#pragma once

#include <NifFile.hpp>

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <sstream>
#include <string_view>
#include <vector>

namespace orm::nifio {

void convertLegacy(nifly::NifFile& file,bool headParts);

// Returns the exact byte extent of the declared model. Existing resources
// can have a stale tail. It must never reach the scene reader or an export.
std::size_t load(nifly::NifFile& file,std::string_view bytes,std::uint32_t maxBlocks=16384);

struct SceneItem {
    nifly::NiAVObject* object;
    nifly::NiNode* parent;
};

enum class Roots { all,first };

// GetShapes() and GetRootNode() inspect block storage. The engine visits
// the footer roots and their non-null children, in order. A disconnected
// shape, group or bone must not win a lookup by appearing earlier on disk.
inline std::vector<SceneItem> scene(nifly::NifFile& file,Roots mode=Roots::all,bool tree=false)
{
    auto& header=file.GetHeader();
    const auto& roots=header.GetRootBlockIds();
    struct Pending {std::uint32_t block; nifly::NiNode* parent; unsigned depth;};
    constexpr std::size_t maxObjects=32768, maxLinks=maxObjects*4;
    if (roots.empty() || roots.size()>maxObjects) throw std::invalid_argument("Invalid NIF roots");
    std::vector<Pending> todo;
    for (std::size_t i=mode==Roots::first ? 1 : roots.size();i;--i) todo.push_back({roots[i-1],nullptr,0});
    std::vector<bool> used(header.GetNumBlocks());
    std::vector<SceneItem> result;
    std::size_t links{};
    while (!todo.empty()) {
        const auto [index,parent,depth]=todo.back();
        todo.pop_back();
        if (index==nifly::NIF_NPOS) continue;
        if (index>=used.size()) throw std::invalid_argument("Invalid scene link");
        auto* object=header.GetBlock<nifly::NiAVObject>(index);
        if (!object) {
            if (tree && parent) throw std::invalid_argument("Invalid head child");
            continue;
        }
        if (used[index]) {
            if (tree) throw std::invalid_argument("Repeated child in head tree");
            continue;
        }
        if ((tree && depth>128) || result.size()>=maxObjects) throw std::invalid_argument("Excessive scene tree");
        used[index]=true;
        result.push_back({object,parent});
        if (auto* node=dynamic_cast<nifly::NiNode*>(object)) {
            const auto count=node->childRefs.GetSize();
            if (count>maxLinks-links) throw std::invalid_argument("Too many scene links");
            links+=count;
            for (auto i=count;i;--i) todo.push_back({node->childRefs.GetBlockRef(i-1),node,depth+1});
        }
    }
    if (result.empty()) throw std::invalid_argument("No visible NIF root");
    return result;
}

inline std::vector<nifly::NiShape*> shapes(nifly::NifFile& file,bool tree=false)
{
    std::vector<nifly::NiShape*> result;
    for (const auto& entry:scene(file,Roots::all,tree))
        if (auto* shape=dynamic_cast<nifly::NiShape*>(entry.object)) result.push_back(shape);
    return result;
}

}  // namespace orm::nifio
