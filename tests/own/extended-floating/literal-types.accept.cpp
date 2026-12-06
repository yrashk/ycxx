// [lex.fcon], [conv.rank], [expr.arith.conv]. The optional types retain
// distinct identities and round in their own format.
// XFAIL: clang Clang 23 does not provide extended binary32 or binary64.
using F32 = decltype(1.0f32);
using F64 = decltype(1.0F64);
static_assert(__is_same(F32, _Float32) && __is_same(F64, _Float64));
static_assert(!__is_same(F32, float) && !__is_same(F64, double));
static_assert(__is_same(decltype(1.0F32 + 1.0f), F32));
static_assert(__is_same(decltype(1.0f64 + 1.0), F64));
static_assert(__is_same(decltype(1.0f32 + 1.0f64), F64));
static_assert(16777217.0F32 == 0x1p24f32);
static_assert(9007199254740993.0F64 == 0x1p53f64);

constexpr int pick(F32) { return 1; }
constexpr int pick(F64) { return 2; }
constexpr int pick(long long) { return 3; }
static_assert(pick(0.5f) == 1 && pick(0.5) == 2);

constexpr F32 zero{};
struct Member {
  static constexpr F32 value{2.0f32};
  F64 component;
  int next() { return 3; }
};
static_assert(zero == 0.0f32 && Member::value == 2.0f32);
