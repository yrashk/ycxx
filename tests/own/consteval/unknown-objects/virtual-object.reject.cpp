// #2140, [expr.const] (P2280): an object not usable in constant expressions has a
// constexpr-unknown dynamic type, so a virtual call on it is not a constant expression. Clang 23
// agrees; GCC 16.2 dispatches to the declared type (docs/compatibility.toml,
// `constexpr-unknown-object-virtual-call`).
// XFAIL: gcc accepts the call, dispatching to the declared type's final overrider
struct V { virtual constexpr int g() const { return 2; } };
extern const V v;
static_assert(v.g() == 2);  //! error
