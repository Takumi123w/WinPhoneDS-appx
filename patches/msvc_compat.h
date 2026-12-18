// Compatibility shims so the melonDS core (written for GCC/Clang) builds with MSVC cl.exe
// for ARM32 (Windows Phone 10). Force-included via the CL environment variable.
#pragma once
#if defined(_MSC_VER) && defined(__cplusplus) && !defined(__clang__) && !defined(__GNUC__)
#include <intrin.h>
#include <cstdlib>

// GCC/Clang attributes: dropped on MSVC (none of the compiled code depends on them for layout).
#define __attribute__(x)
#define __attribute(x)
#define __builtin_available(...) (1)

inline int melon_ctz32(unsigned long x) { unsigned long i = 0; _BitScanForward(&i, x); return (int)i; }
inline int melon_ctzll(unsigned long long x) {
    unsigned long i = 0;
    if ((unsigned long)x) { _BitScanForward(&i, (unsigned long)x); return (int)i; }
    _BitScanForward(&i, (unsigned long)(x >> 32));
    return (int)i + 32;
}
inline int melon_clzll(unsigned long long x) {
    unsigned long i = 0;
    unsigned long hi = (unsigned long)(x >> 32);
    if (hi) { _BitScanReverse(&i, hi); return 31 - (int)i; }
    _BitScanReverse(&i, (unsigned long)x);
    return 63 - (int)i;
}

#define __builtin_ctz(x) melon_ctz32((unsigned long)(x))
#define __builtin_ctzll(x) melon_ctzll((unsigned long long)(x))
#define __builtin_clzll(x) melon_clzll((unsigned long long)(x))
#define __builtin_bswap32(x) _byteswap_ulong((unsigned long)(x))
#define __builtin_bswap64(x) _byteswap_uint64((unsigned long long)(x))
#define __builtin_rotateleft32(x, n) _rotl((unsigned int)(x), (int)(n))
#define __builtin_rotateleft64(x, n) _rotl64((unsigned long long)(x), (int)(n))
#define __builtin_unreachable() __assume(0)
#define __builtin_trap() __debugbreak()
#define __builtin_expect(x, y) (x)
#define __builtin_prefetch(...) ((void)0)
#define __builtin_assume(x) __assume(x)
#endif
