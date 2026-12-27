#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Only the harness shares this POD log. The client declares the concrete
// virtual slots independently and never includes the production adapter.
struct OverlayTrace {
    void *player{},*other{},*npc{},*root{},*skeleton{},*shape{},*node{},*set{},*armor{},*addon{};
    void *ref{},*parent{},*source{},*textures{};
    std::array<char,48> action{},name{},path{},extra{},extraPath{};
    unsigned first{},second{},changes{},erases{},reverts{},failures{};
    bool diffuse{},immediate{},enabled{};
};
