// [dcl.enum] and [dcl.type.decltype]. Test the base without a value conversion.
enum E : int { Zero };
E x;
static_assert(__is_same(__underlying_type(decltype(x)), int));
