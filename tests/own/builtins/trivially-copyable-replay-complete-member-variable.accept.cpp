// #1934: a complete class with a class-valued member, through a variable template.
struct Member { int payload; };
struct Container { Member member; };
template<class T> constexpr bool copied = __is_trivially_copyable(T);

static_assert(copied<Container>);
