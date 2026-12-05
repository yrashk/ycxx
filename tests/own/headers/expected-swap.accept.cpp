// #2564: <expected> compiles; expected::__swap_value_with_error evaluated `if constexpr
// (__cfg::exceptions)` with an object imported for its `expected& __rhs` parameter, which the
// template definition has none of ([temp.dep.type]).
#include <expected>

int value(const std::expected<int, long>& e) { return e.has_value() ? *e : int(e.error()); }
