#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

struct OverrideTrace {
    void *actor{},*other{},*armor{},*addon{},*node{},*texture{};
    void *ref{},*object{},*item{},*part{};
    std::array<unsigned,4> applied{},submitted{},cleared{};
    unsigned mask{};
    bool first{},now{},debug{};
};
