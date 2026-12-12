// #2951: Type checking need not evaluate this operand.
// XFAIL: clang Clang requires a complete pointee for __builtin_launder.
struct Opaque;
static_assert(__is_same(decltype(__builtin_launder(static_cast<Opaque*>(nullptr))), Opaque*));
