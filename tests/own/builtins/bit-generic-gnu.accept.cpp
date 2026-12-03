// XFAIL: clang Clang 23 has neither __builtin_parityg, __builtin_ffsg nor __builtin_clrsbg (docs/compatibility.toml, gnu-generic-bit-builtins).
// GCC's type-generic `__builtin_parityg` (unsigned), `__builtin_ffsg` and `__builtin_clrsbg`
// (signed) in constant evaluation.
#if !__has_builtin(__builtin_parityg) || !__has_builtin(__builtin_ffsg) || !__has_builtin(__builtin_clrsbg)
#error a type-generic bit builtin is unavailable
#endif

__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;

static_assert(__is_same(decltype(__builtin_parityg(1u)), int));
static_assert(__is_same(decltype(__builtin_ffsg((signed char)1)), int));
static_assert(__is_same(decltype(__builtin_clrsbg((i128)1)), int));

static_assert(__builtin_parityg(0u) == 0);
static_assert(__builtin_parityg(7u) == 1);
static_assert(__builtin_parityg((unsigned char)0xff) == 0);
static_assert(__builtin_parityg(1ull << 63) == 1);
static_assert(__builtin_parityg(((u128)1 << 64) | 1) == 0);
static_assert(__builtin_parityg((u128)1 << 127) == 1);

// One more than the index of the lowest set bit; 0 for zero.
static_assert(__builtin_ffsg(0) == 0);
static_assert(__builtin_ffsg(8) == 4);
static_assert(__builtin_ffsg(-1) == 1);
static_assert(__builtin_ffsg((signed char)-128) == 8);
static_assert(__builtin_ffsg((short)0) == 0);
static_assert(__builtin_ffsg(1ll << 62) == 63);
static_assert(__builtin_ffsg((i128)1 << 100) == 101);
static_assert(__builtin_ffsg((i128)0) == 0);

// The bits after the sign bit that equal it.
static_assert(__builtin_clrsbg(0) == 31);
static_assert(__builtin_clrsbg(-1) == 31);
static_assert(__builtin_clrsbg(1) == 30);
static_assert(__builtin_clrsbg(0x4000'0000) == 0);
static_assert(__builtin_clrsbg((signed char)1) == 6);
static_assert(__builtin_clrsbg((signed char)-128) == 0);
static_assert(__builtin_clrsbg((short)-2) == 14);
static_assert(__builtin_clrsbg(-1ll) == 63);
static_assert(__builtin_clrsbg((i128)-1) == 127);
static_assert(__builtin_clrsbg((i128)0) == 127);
static_assert(__builtin_clrsbg((i128)1 << 64) == 62);
static_assert(__builtin_clrsbg(-((i128)1 << 64)) == 63);
