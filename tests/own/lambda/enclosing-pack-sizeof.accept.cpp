// `sizeof...` of the enclosing function template's parameter pack in a lambda, in a constant
// expression ([expr.sizeof]/5, [expr.prim.lambda.capture], [expr.const]).
template<class... Args> constexpr unsigned long count(Args... args) { return [&] { return sizeof...(args); }(); }
static_assert(count() == 0);
static_assert(count(1, 2, 3) == 3);
template<class... Args> constexpr unsigned long nested(Args... args) { return [=] { return [&] { return sizeof...(args); }(); }(); }
static_assert(nested(1, 2) == 2);
