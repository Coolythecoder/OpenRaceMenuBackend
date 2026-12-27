#pragma once

namespace orm::materials {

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
