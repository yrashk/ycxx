// [basic.extended.fp], [dcl.type.simple]. The GNU keywords `_Float32` and `_Float64` name the
// extended types as decl-specifiers, at namespace scope and as members, followed by each kind
// of declarator or member that can come next (docs/EXTENSIONS.md).
// XFAIL: clang Clang 23 does not provide extended binary32 or binary64.
_Float32 a = 1.0f32;
_Float64 b, *pb = &b;
_Float32 f(_Float32);
static const _Float64 c = 2.0f64;
_Float32 const typedef T32;
using T64 = _Float64;
_Float32 arr[2] = {1.0f32, 2.0f32};
_Float32 (*fp)(_Float32) = f;
_Float32 f(_Float32 x) { return x; }
struct S {
  _Float32 m;
  _Float64 n = 1.0f64;
  _Float32 g();
  _Float32 h() { return m; }
  static constexpr _Float64 k = 3.0f64;
  _Float32 pair[2];
  _Float32 (*callback)(_Float32);
  _Float64 const& ref() const { return n; }
  int after;
};
_Float32 S::g() { return m + 1.0f32; }
static_assert(__is_same(decltype(a), _Float32) && __is_same(decltype(c), const _Float64));
static_assert(__is_same(T32, const _Float32) && __is_same(T64, _Float64));
static_assert(__is_same(decltype(S::k), const _Float64) && S::k == 3.0f64);
static_assert(sizeof(S) == 40 && __builtin_offsetof(S, after) == 32);
