// [lex.icon] Table 8 (#3940): nondecimal `z`/`Z` literals try the signed integer type
// corresponding to `std::size_t` first and `std::size_t` second.
// XFAIL: gcc GCC 16.2 selects long for nondecimal z literals above the signed limit; -fcompat=gcc follows it (docs/compatibility.toml, nondecimal-size-literal-signed-type)

using size_t = decltype(sizeof(0));

static_assert(__is_same(decltype(0z), long));
static_assert(__is_same(decltype(0x0z), long));
static_assert(__is_same(decltype(0x7fffffffffffffffz), long));
static_assert(0x7fffffffffffffffz == 9223372036854775807L);

static_assert(__is_same(decltype(0x8000000000000000z), size_t));
static_assert(0x8000000000000000z == (size_t{1} << 63));
static_assert(__is_same(decltype(0xffffffffffffffffZ), size_t));
static_assert(0xffffffffffffffffZ == ~size_t{0});

static_assert(__is_same(decltype(01000000000000000000000z), size_t));
static_assert(01000000000000000000000z == (size_t{1} << 63));
static_assert(__is_same(decltype(0b1000000000000000000000000000000000000000000000000000000000000000Z), size_t));
static_assert(0b1000000000000000000000000000000000000000000000000000000000000000Z == (size_t{1} << 63));

static_assert(__is_same(decltype(0uz), size_t));
static_assert(__is_same(decltype(0xffffffffffffffffuz), size_t));
static_assert(0xffffffffffffffffuz == ~size_t{0});
