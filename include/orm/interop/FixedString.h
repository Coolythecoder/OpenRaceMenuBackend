#pragma once

#include <cstddef>
#include <string>
namespace orm::interop {
// Extra virtuals beyond IPluginInterface.h use StringTable.h values by
// reference or in a returned vector. Preserve the MSVC x64 release layout.
struct FixedString {
    std::string text;
    std::size_t hash{};
};
#if defined(_MSC_VER) && defined(_WIN64) && !_ITERATOR_DEBUG_LEVEL
static_assert(sizeof(FixedString)==40 && alignof(FixedString)==8);
#endif
} // namespace orm::interop
