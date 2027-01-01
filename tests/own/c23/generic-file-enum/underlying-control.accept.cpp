// [dcl.enum] and [dcl.type.decltype]. C++ distinguishes the enum from its base.
enum Mode : int { Off, On };
extern Mode state;
static_assert(__is_same(decltype(state), Mode));
static_assert(__is_same(__underlying_type(Mode), int));
