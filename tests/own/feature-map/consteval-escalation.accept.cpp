// [expr.const.imm]: substitution turns the constexpr specialization into an immediate function.
consteval int id(int x) { return x; }
template<class T> constexpr int forward(T x) { return id(x); }
static_assert(forward(42) == 42);
