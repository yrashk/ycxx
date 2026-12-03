// #1934: a complete class with a class-valued member, through a replayed base-clause operand.
template<bool> struct Flag {};
struct Member { int payload; };
struct Container { Member member; };
template<class T> struct Check : Flag<__is_trivially_copyable(T)> {};

Flag<true>* demand(Check<Container>* value) { return value; }
