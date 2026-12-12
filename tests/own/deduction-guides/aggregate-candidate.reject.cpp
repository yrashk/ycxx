// #1707: the aggregate deduction candidate is not formed, or deduction fails, for these
// initializers ([over.match.class.deduct]/1, [dcl.init.aggr]): more initializers than elements,
// an empty list, a nested list for a non-array element, brace elision in a parenthesized list,
// a class template with a deduction-guide, a pack element deduced inconsistently or longer than
// its initializers allow, a non-trailing pack that would need elements, a non-aggregate, a
// designator naming no member or a member that does not deduce, and copy-initialization.
template <class T> struct Agg { T v; };
template <class T> struct S { T x; T y; };
template <class T> struct Nested { S<int> s; T t; };
template <class T> struct Guided { T v; };
template <class T> Guided(T*) -> Guided<T>;
template <class... T> struct Types {};
template <class... T> struct F : Types<T...>, T... {};
template <class... T> struct F2 : T..., Types<T...> {};
template <class T> struct Priv { int k; private: T v; };
template <class T> union Un { T a; int b; };
template <class T> struct Virt : virtual Agg<T> { };
struct X {};
struct Y {};
struct W { operator Y(); };
Agg too_many{1, 2}; //! error
Agg empty{}; //! error
Agg nested{{1}}; //! error
Nested paren(1, 2, 3); //! error
Guided guided{1}; //! error
F conflict{Types<X, Y>{}, X{}, W{}}; //! error
F longer{Types<X>{}, X{}, X{}}; //! error
F2 nonempty{Types<X>{}}; //! error
Priv priv{1}; //! error
Un union_b{.b = 1}; //! error
Agg unknown{.w = 1}; //! error
Agg copy_init = 1; //! error
Virt virt{Agg<int>{1}}; //! error
