// [bit.cast]: binary32 and binary64 scalars and the unsigned integers of their width.
constexpr double from_bits = __builtin_bit_cast(double, 0x3ff8000000000000ULL);
static_assert(from_bits == 1.5);
static_assert(__builtin_bit_cast(unsigned long long, 1.0) == 0x3ff0000000000000ULL);
static_assert(__builtin_bit_cast(unsigned int, -2.0f) == 0xc0000000u);
static_assert(__builtin_bit_cast(float, 0x3f800000u) == 1.0f);
// A NaN keeps its payload through both directions.
constexpr double nan_bits = __builtin_bit_cast(double, 0x7ff0000000000123ULL);
static_assert(nan_bits != nan_bits);
static_assert(__builtin_bit_cast(unsigned long long, nan_bits) == 0x7ff0000000000123ULL);
