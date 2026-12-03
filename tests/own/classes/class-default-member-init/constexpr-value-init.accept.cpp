// [dcl.init.general]/9, [class.default.ctor]/4, [expr.const]: value-initializing an aggregate whose
// implicit default constructor is not trivial zero-initializes it first, so a member without a
// default is 0 and the object is a constant (#118, docs/compatibility.toml
// value-init-class-default-constant).
// XFAIL: gcc GCC 16 rejects the value-initialized aggregate as not a constant expression.
struct KV { int key; int value; };
struct P { int a; KV slot{1, 2}; };

constexpr P p = P();
static_assert(p.a == 0 && p.slot.key == 1 && p.slot.value == 2);
constexpr P q{};
static_assert(q.a == 0 && q.slot.value == 2);
