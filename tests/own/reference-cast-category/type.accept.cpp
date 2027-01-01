// [expr.static.cast], [expr.cast] and [dcl.type.decltype].
struct Box { int n; };
extern int number;
extern Box box;
static_assert(__is_same(decltype(static_cast<const int&>(number)), const int&));
static_assert(__is_same(decltype((const int&)number), const int&));
static_assert(__is_same(decltype(static_cast<const Box&>(box)), const Box&));
static_assert(__is_same(decltype(static_cast<const Box&>(Box{1})), const Box&));
static_assert(__is_same(decltype((static_cast<const Box&>(box).n)), const int&));
static_assert(__is_same(decltype(static_cast<const Box&&>(box)), const Box&&));
