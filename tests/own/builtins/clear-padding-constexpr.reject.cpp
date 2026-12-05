// #328, [expr.const.core]: `__builtin_clear_padding` is not a constant expression in GCC 16.2 and
// Clang 23.1.5; libycxx's `std::atomic` calls it only under `if !consteval`. Keep the call and the
// required evaluation on one diagnostic line.
struct IC { int a; char c; };
constexpr int clear() { IC x{1, 2}; __builtin_clear_padding(&x); return x.a + x.c; } static_assert(clear() == 3); //! error
