// GNU type-generic bit counts in constant evaluation: `__builtin_ctzg`, `__builtin_clzg` (with and
// without the `int` fallback for zero) and `__builtin_popcountg`, on each unsigned integer type.
#if !__has_builtin(__builtin_ctzg) || !__has_builtin(__builtin_clzg) || !__has_builtin(__builtin_popcountg)
#error a type-generic bit builtin is unavailable
#endif

__extension__ typedef unsigned __int128 u128;

static_assert(__is_same(decltype(__builtin_ctzg((unsigned char)1)), int));
static_assert(__is_same(decltype(__builtin_clzg(1ull, 0)), int));
static_assert(__is_same(decltype(__builtin_popcountg((u128)1)), int));

// Trailing zeros.
static_assert(__builtin_ctzg((unsigned char)0x80) == 7);
static_assert(__builtin_ctzg((unsigned short)0x100) == 8);
static_assert(__builtin_ctzg(40u) == 3);
static_assert(__builtin_ctzg(1ul << 63) == 63);
static_assert(__builtin_ctzg(1ull << 40) == 40);
static_assert(__builtin_ctzg((u128)1 << 64) == 64);
static_assert(__builtin_ctzg((u128)1 << 127) == 127);
static_assert(__builtin_ctzg((u128)12) == 2);
static_assert(__builtin_ctzg(u8'\x10') == 4);
static_assert(__builtin_ctzg(u'\x0200') == 9);
static_assert(__builtin_ctzg(U'\x10000') == 16);

// Leading zeros, counted in the operand's own width.
static_assert(__builtin_clzg((unsigned char)1) == 7);
static_assert(__builtin_clzg((unsigned short)1) == 15);
static_assert(__builtin_clzg(1u) == 31);
static_assert(__builtin_clzg(~0u) == 0);
static_assert(__builtin_clzg(1ull) == 63);
static_assert(__builtin_clzg((u128)1) == 127);
static_assert(__builtin_clzg((u128)1 << 64) == 63);
static_assert(__builtin_clzg((u128)1 << 63) == 64);
static_assert(__builtin_clzg(~(u128)0) == 0);

// The fallback is the result for zero only. It is an `int` after integral promotion.
static_assert(__builtin_ctzg(0u, 42) == 42);
static_assert(__builtin_ctzg(8u, 42) == 3);
static_assert(__builtin_ctzg((unsigned char)0, -1) == -1);
static_assert(__builtin_ctzg((unsigned char)0x40, -1) == 6);
static_assert(__builtin_ctzg(0ull, 64) == 64);
static_assert(__builtin_ctzg((u128)0, 128) == 128);
static_assert(__builtin_ctzg((u128)1 << 100, 0) == 100);
static_assert(__builtin_clzg((unsigned short)0, (short)16) == 16);
static_assert(__builtin_clzg((unsigned short)0x8000, 16) == 0);
static_assert(__builtin_clzg(0u, 'a') == 'a');
static_assert(__builtin_clzg((u128)0, 7) == 7);
static_assert(__builtin_clzg((u128)3, 7) == 126);

// Set bits.
static_assert(__builtin_popcountg(0u) == 0);
static_assert(__builtin_popcountg((unsigned char)0xff) == 8);
static_assert(__builtin_popcountg((unsigned short)0xa5a5) == 8);
static_assert(__builtin_popcountg(~0u) == 32);
static_assert(__builtin_popcountg(0x8000'0000'0000'0001ull) == 2);
static_assert(__builtin_popcountg(~(u128)0) == 128);
static_assert(__builtin_popcountg(((u128)0xf << 64) | 1) == 5);

// `std::countr_zero`'s and `std::countl_zero`'s forms, through a template.
template <class T>
constexpr int countr_zero(T x) { return __builtin_ctzg(x, int(sizeof(T) * 8)); }
template <class T>
constexpr int countl_zero(T x) { return __builtin_clzg(x, int(sizeof(T) * 8)); }
static_assert(countr_zero((unsigned char)0) == 8);
static_assert(countr_zero(0ull) == 64);
static_assert(countr_zero((u128)0) == 128);
static_assert(countr_zero(96u) == 5);
static_assert(countl_zero((unsigned short)0) == 16);
static_assert(countl_zero(0u) == 32);
static_assert(countl_zero((u128)1 << 70) == 57);
static_assert(countl_zero((unsigned char)0x10) == 3);

// The operand is an lvalue of a reference parameter.
constexpr int through_reference(const unsigned long long& r) { return __builtin_ctzg(r, -1); }
static_assert(through_reference(1ull << 33) == 33);
static_assert(through_reference(0) == -1);

// A requires-expression probing the call is unsatisfied for an invalid operand.
template <class T>
concept counts = requires(T t) { __builtin_ctzg(t); };
static_assert(counts<unsigned>);
static_assert(!counts<int>);
static_assert(!counts<double>);
