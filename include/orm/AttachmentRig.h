#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

namespace orm::attachments {

// Bound parent traversal for detached equipment, including malformed node cycles.
template<class Object>
bool descendsFrom(const Object* tree, const Object* part)
{
    for (unsigned depth=0; part && depth<256; ++depth, part=part->parent)
        if (part==tree) return true;
    return false;
}

// SKSE can expose the same scene as both views. It is third person in that
// case. A retained object is not proof of membership after a 3D rebuild.
template<class Object>
bool inView(const Object* third, const Object* first, bool useFirst,
    const Object* tree, const Object* part)
{
    const auto* expected = useFirst ? first : third;
    if (!expected || (useFirst && first == third) || !tree || !part) return false;
    const auto belongs = [&](const Object* p) {
        for (unsigned depth = 0; p && depth < 256; ++depth, p = p->parent) {
            if (p == expected) return true;
            if (p == third || p == first) return false;
        }
        return false;
    };
    return belongs(tree) && belongs(part);
}

// A holder belongs under NPC Root, while bones (including siblings of NPC
// Root) and the NiSkinInstance root parent use the full actor 3D for this view.
// These pointers live only for the current game-thread attachment operation.
template<class Node>
Node* holderParent(Node* view)
{
    if (!view) return nullptr;
    auto* npc=view->GetObjectByName("NPC Root [Root]");
    return npc ? npc->AsNode() : view;
}

template<class Object,class Skin>
void bindBones(Object* view,Object* holder,const Skin& source,Skin& target,std::uint32_t count)
{
    if (!view || !count || count>4096 || !source.bones || !target.bones || !target.boneWorldTransforms ||
        target.bones==source.bones || target.boneWorldTransforms==source.boneWorldTransforms)
        throw std::runtime_error("Missing or shared skeleton data");

    // Never bind to a transient bone from a group about to be replaced.
    std::vector<Object*> bones;
    bones.reserve(count);
    for (std::uint32_t i=0;i<count;++i) {
        auto* bone=source.bones[i];
        if (!bone || bone->name.empty()) throw std::runtime_error("Missing source bone");
        auto* mapped=view->GetObjectByName(bone->name);
        if (!mapped) throw std::runtime_error("Missing actor bone " + std::string(bone->name.c_str()));
        auto* ancestor=mapped;
        for (unsigned depth=0;ancestor && ancestor!=view && depth<256;++depth) {
            if (ancestor==holder) throw std::runtime_error("Attachment cannot own a skeleton bone");
            ancestor=ancestor->parent;
        }
        if (ancestor!=view) throw std::runtime_error("Invalid actor bone hierarchy");
        bones.push_back(mapped);
    }
    for (std::uint32_t i=0;i<count;++i) {
        target.bones[i]=bones[i];
        target.boneWorldTransforms[i]=&bones[i]->world;
    }
    target.rootParent=view;
}

} // namespace orm::attachments
