// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

struct ServicesTrace {
    void* actor{};
    void* npc{};
    unsigned saves{},loads{},flags{},resets{},faces{},failed{};
    unsigned delivered[7]{};
};
