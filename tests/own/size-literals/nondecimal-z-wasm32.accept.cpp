// [lex.icon] Table 8 (#3940) on ILP32 wasm32: nondecimal `z`/`Z` literals above the 32-bit
// signed limit select `std::size_t` (unsigned long on wasm32).
// FLAGS: --target=wasm32-unknown-unknown
// XFAIL: gcc GCC selects its target without --target

using size_t = decltype(sizeof(0));
static_assert(sizeof(size_t) == 4);

static_assert(__is_same(decltype(0x7fffffffz), long));
static_assert(0x7fffffffz == 2147483647L);

static_assert(__is_same(decltype(0x80000000z), size_t));
static_assert(0x80000000z == (size_t{1} << 31));
static_assert(__is_same(decltype(0xffffffffZ), size_t));
static_assert(0xffffffffZ == ~size_t{0});

static_assert(__is_same(decltype(020000000000z), size_t));
static_assert(020000000000z == (size_t{1} << 31));
static_assert(__is_same(decltype(0b10000000000000000000000000000000Z), size_t));
static_assert(0b10000000000000000000000000000000Z == (size_t{1} << 31));

static_assert(__is_same(decltype(4294967295uz), size_t));
static_assert(4294967295uz == ~size_t{0});
