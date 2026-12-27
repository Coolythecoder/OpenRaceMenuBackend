// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <cstring>

// Test-only POD wire objects. Nothing with a local CRT allocator crosses
// the DLL boundary. The two sides declare their virtual interfaces separately.
struct SKSESerializationInterface {
    std::array<unsigned char,512> bytes{};
    std::uint32_t size{},cursor{};
    bool append(const void* payload,std::uint32_t length)
    {
        if (length>bytes.size()-size) return false;
        std::memcpy(bytes.data()+size,payload,length);
        size+=length;
        return true;
    }
    bool read(void* out,std::uint32_t length)
    {
        if (cursor>size || length>size-cursor) return false;
        std::memcpy(out,bytes.data()+cursor,length);
        cursor+=length;
        return true;
    }
};
class VMValue {
public:
    bool value{true};
};
