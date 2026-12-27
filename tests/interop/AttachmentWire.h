// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>

enum class AttachmentFault {none,link,insert,update,morph,material};
struct AttachmentTrace {
    void* player{};
    void* npc{};
    void (*onMorph)(){};
    AttachmentFault fault{};
    unsigned preparations{},updates{},morphs{},materials{},filtered{},refreshes{},failures{},live{};
};
struct AttachmentState {
    void* group{};
    unsigned marked{},others{},deferred{};
    bool holder{},tracked{};
};
