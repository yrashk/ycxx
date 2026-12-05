// The level of `__builtin_return_address` and `__builtin_frame_address` converts to `unsigned int`
// as an argument does, from a floating or unscoped enumeration constant too, as GCC and Clang
// take it (#2097).
enum level { one = 1 };
void* floating() { return __builtin_frame_address(1.0); }
void* enumerator() { return __builtin_return_address(one); }
constexpr unsigned depth = 2;
void* constant() { return __builtin_frame_address(depth); }
