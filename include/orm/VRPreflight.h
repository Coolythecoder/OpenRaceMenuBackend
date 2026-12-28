// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>
#include <REX/W32/BCRYPT.h>
#include <REX/W32/KERNEL32.h>

namespace orm::vr {
// The VR trial is matched against the original 0.328.0 release CSV (24,900
// entries, CRLF). A version string or row count cannot verify the offsets.
inline constexpr auto libraryName = L"version-1-4-15-0.csv";
inline constexpr std::uint32_t libraryBytes = 386219;
using Digest = std::array<std::uint8_t,32>;
inline constexpr Digest librarySHA256{
    0x91,0x06,0x79,0xf6,0xb2,0xa2,0x76,0x38,0x5b,0xfb,0x3b,0x67,0xb3,0x1f,0x7f,0xa2,
    0xd7,0x6b,0x53,0x91,0x5d,0x7e,0x75,0x2a,0xbf,0xa7,0x57,0xf1,0xaf,0x47,0x7a,0x18};

inline bool matches(std::istream& input, std::uint32_t size, const Digest& expected)
{
    namespace win = REX::W32;
    std::vector<std::uint8_t> bytes(size);
    if (!input.read(reinterpret_cast<char*>(bytes.data()),size) ||
        input.peek()!=std::char_traits<char>::eof() || input.bad()) return false;
    // The preview companion also includes the Windows SDK. Qualify the REX
    // wrappers and avoid the SDK's algorithm and success macros here.
    win::BCRYPT_ALG_HANDLE algorithm{};
    if (win::BCryptOpenAlgorithmProvider(&algorithm,L"SHA256")<0) return false;
    win::BCRYPT_HASH_HANDLE hash{};
    Digest actual{};
    const bool ok=win::BCryptCreateHash(algorithm,&hash)>=0 &&
        win::BCryptHashData(hash,bytes.data(),size)>=0 &&
        win::BCryptFinishHash(hash,actual.data(),static_cast<std::uint32_t>(actual.size()))>=0;
    if (hash) win::BCryptDestroyHash(hash);
    win::BCryptCloseAlgorithmProvider(algorithm);
    return ok && actual==expected;
}

inline bool competingProvider() noexcept
{
    return REX::W32::GetModuleHandleW(L"skeevr.dll") || REX::W32::GetModuleHandleW(L"skee64.dll");
}

inline bool preflight(const std::filesystem::path& plugins)
{
    if (competingProvider() || std::filesystem::exists(plugins/L"skeevr.dll") ||
        std::filesystem::exists(plugins/L"skee64.dll")) {
        REX::W32::OutputDebugStringA("OpenRaceMenu VR: conflicting skeevr.dll or skee64.dll.\n");
        return false;
    }
    std::ifstream csv(plugins/libraryName,std::ios::binary);
    if (!csv || !matches(csv,libraryBytes,librarySHA256)) {
        REX::W32::OutputDebugStringA("OpenRaceMenu VR: expected the original VR Address Library 0.328.0 CSV.\n");
        return false;
    }
    return true;
}
}  // namespace orm::vr
