// [temp.arg.nontype]/2, [temp.deduct.guide]: a conditional whose alternatives are another
// enumeration's enumerators does not convert to the scoped enumeration parameter (#1781).
template <class T> concept Four = sizeof(T) == 4;
enum class kind { unsized, sized };
enum class other { a, b };
template <class I, kind k = kind::unsized> struct E { E(I) {} };
template <class R> E(R) -> E<R, Four<R> ? other::a : other::b>;  //! error
E<int> use(1);
