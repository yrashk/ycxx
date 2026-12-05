// The level of `__builtin_return_address` and `__builtin_frame_address` initializes an
// `unsigned int` parameter, and neither call is a constant expression ([expr.const]) (#2097).
int object;
void* pointer() { return __builtin_frame_address(&object); } //! error
enum class scoped { zero };
void* enumeration() { return __builtin_return_address(scoped::zero); } //! error
void* missing() { return __builtin_return_address(); } //! error
constexpr void* folded = __builtin_frame_address(0); //! error
