// [meta.unary.prop]: value-initialization of an aggregate class.
struct Ready { int payload; };
static_assert(__is_constructible(Ready));
