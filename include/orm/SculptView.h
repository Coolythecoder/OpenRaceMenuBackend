#pragma once

#include "orm/Graphics.h"
#include "orm/Sculpt.h"

#include <memory>

namespace orm::graphics {

struct Paint {
    void* diffuse{};
    void* tintMap{};
    std::array<float,3> tint{1,1,1};
    float opacity{1};
    float alphaCutoff{};
    bool blending{};
};

class SculptView {
public:
    SculptView();
    ~SculptView();
    SculptView(const SculptView&) = delete;
    SculptView& operator=(const SculptView&) = delete;
    // Keep this editor alive and keep its mesh topology fixed for all draws.
    // Opening another head, including a failed attempt, retires the old view.
    Texture create(void* device, const sculpt::Editor&, std::span<const Paint>,bool engineDisplay=false);
    bool draw(const sculpt::Editor&);

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}  // namespace orm::graphics
