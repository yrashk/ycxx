// [dcl.type.decltype]. Check both member types without constructing an object.
struct s1 { struct s2 *s2p; };
struct s2 { struct s1 *s1p; };
static_assert(__is_same(decltype(s1::s2p), s2 *));
static_assert(__is_same(decltype(s2::s1p), s1 *));
