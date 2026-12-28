// SPDX-License-Identifier: GPL-3.0-or-later
#include "orm/VRPreflight.h"
#include <iostream>
#include <sstream>

#define REQUIRE(x) do { if (!(x)) { std::cerr << "Failed: " #x << '\n'; return 1; } } while (false)

int wmain(int argc, wchar_t** argv)
{
    using namespace orm::vr;
    REQUIRE(argc==1 || argc==2);
    // SHA-256("abc"). This test is independent of the external CSV.
    constexpr Digest expected{
        0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
        0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    std::istringstream good("abc"), changed("abd"), truncated("ab"), extra("abcd");
    REQUIRE(matches(good,3,expected));
    REQUIRE(!matches(changed,3,expected));
    REQUIRE(!matches(truncated,3,expected));
    REQUIRE(!matches(extra,3,expected));
    REQUIRE(!competingProvider());

    // Optional local integration check. Never include the Address Library in
    // a distribution and never edit the copy supplied by the developer.
    if (argc==2) {
        const auto path=std::filesystem::absolute(argv[1]);
        REQUIRE(path.filename()==libraryName);
        REQUIRE(preflight(path.parent_path()));
        std::ifstream file(path,std::ios::binary);
        std::string bytes(libraryBytes,'\0');
        REQUIRE(file.read(bytes.data(),libraryBytes));
        bytes.back()^=1;
        std::istringstream corrupt(bytes);
        REQUIRE(!matches(corrupt,libraryBytes,librarySHA256));
        std::cout << "Verified original 0.328.0 CSV and rejected a one-byte change.\n";
    }
}
