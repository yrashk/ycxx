// [basic.extended.fp], [cpp.predefined]. Advertise the types that the
// pinned <stdfloat> can name, with the corresponding format limits.
// XFAIL: clang Clang 23 does not provide extended binary32 or binary64.
// The libc headers can provide fallback spellings for older GNU dialects.
#include <cstdlib>
#include <stdfloat>
#ifndef __STDCPP_FLOAT32_T__
#error missing binary32 feature macro
#endif
#ifndef __STDCPP_FLOAT64_T__
#error missing binary64 feature macro
#endif
static_assert(__is_same(std::float32_t, decltype(0.0f32)));
static_assert(__is_same(std::float64_t, decltype(0.0f64)));
static_assert(__FLT32_MANT_DIG__ == 24 && __FLT64_MANT_DIG__ == 53);
static_assert(__FLT32_EPSILON__ == 0x1p-23f32 && __FLT64_EPSILON__ == 0x1p-52f64);
