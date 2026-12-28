#pragma once

#include <memory>
#include <utility>

namespace orm::materials {

// The property destructor frees this pointer with the game's allocator.
// A shallow CopyMembers must not transfer ownership, even on allocation failure.
template<class Color, class Allocate>
bool ownEmissiveColor(Color*& slot, const Color* donor, Allocate allocate)
{
    if (slot && slot != donor) return true;
    const auto* source = std::exchange(slot, nullptr);
    auto* storage = allocate();
    if (!storage) return false;
    slot = source ? std::construct_at(storage, *source) : std::construct_at(storage);
    return true;
}

// Engine setup sees the new pair. It may reject it, throw, or synchronously
// install another pair. Keep both previous objects alive through that call.
template<class Shader,class Alpha,class Setup>
bool bindShader(Shader& live,Alpha& opacity,Shader candidate,Alpha alpha,Setup&& setup)
{
    if (!candidate || live.get()==candidate.get()) return false;
    const auto previous=live;
    const auto previousAlpha=opacity;
    live=candidate;
    opacity=alpha;
    const auto ours=[&] {return live.get()==candidate.get() && opacity.get()==alpha.get();};
    const auto rollback=[&] {
        if (!ours()) return;
        live=previous;
        opacity=previousAlpha;
        if (previous) setup(previous.get());
    };
    try {
        if (setup(candidate.get())) return ours();
    } catch (...) {
        try {rollback();} catch (...) {} // Preserve the original setup error.
        throw;
    }
    rollback();
    return false;
}

}  // namespace orm::materials
