// [expr.const.core]/2 (#1890). Keep the asm and required invocation on one diagnostic line.
constexpr int touch(int v) { asm volatile("" : : "r"(v) : "memory"); return v; } static_assert(touch(1) == 1); //! error
