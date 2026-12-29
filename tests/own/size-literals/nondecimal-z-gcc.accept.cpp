// -fcompat=gcc (#3940): GCC 16.2 accepts nondecimal `z`/`Z` literals above the signed limit
// up to the `std::size_t` maximum as `long`, wrapping two's-complement
// (docs/compatibility.toml, nondecimal-size-literal-signed-type).
// FLAGS: -fcompat=gcc
// XFAIL: clang Clang 23 selects std::size_t per [lex.icon], as spec mode does

using size_t = decltype(sizeof(0));

static_assert(__is_same(decltype(0x7fffffffffffffffz), long));
static_assert(0x7fffffffffffffffz == 9223372036854775807L);

static_assert(__is_same(decltype(0x8000000000000000z), long));
static_assert(0x8000000000000000z == (-9223372036854775807L - 1L));
static_assert(__is_same(decltype(0xffffffffffffffffZ), long));
static_assert(0xffffffffffffffffZ == -1L);

static_assert(__is_same(decltype(01000000000000000000000z), long));
static_assert(01000000000000000000000z == (-9223372036854775807L - 1L));
static_assert(__is_same(decltype(0b1000000000000000000000000000000000000000000000000000000000000000Z), long));
static_assert(0b1000000000000000000000000000000000000000000000000000000000000000Z == (-9223372036854775807L - 1L));

static_assert(__is_same(decltype(0xffffffffffffffffuz), size_t));
static_assert(0xffffffffffffffffuz == ~size_t{0});
