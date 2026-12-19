#pragma once

#include <limits>
#include <type_traits>
#ifdef _MSC_VER
#include <intrin.h>
#endif

namespace std20 {

// A simple (and not very correct) implementation of C++20's std::log2p1
template <class T>
constexpr T log2p1(T x) noexcept {
    static_assert(std::is_integral_v<T> && std::is_unsigned_v<T>);
    if (x == 0)
        return 0;
    // Portable loop: _BitScanReverse64 is x64-only and breaks MSVC ARM32 builds.
    T index = 0;
    while (x >>= 1)
        ++index;
    return index + 1;
}

} // namespace std20
