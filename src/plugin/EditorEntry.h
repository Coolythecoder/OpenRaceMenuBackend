// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
namespace RE {class PlayerCharacter;class RaceSexMenu;}
namespace orm::plugin::entry {
void reset(bool playing);
void open(std::uint64_t session);
void cancel(bool possibleReadback=false);
void waitForGeometry(std::uint64_t session);
void sample();
bool restore(std::uint64_t session,RE::PlayerCharacter& player,RE::RaceSexMenu& menu);
} // namespace orm::plugin::entry
