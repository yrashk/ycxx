// A final class template's specializations cannot be bases ([class.derived.general]/5, #1143).
template <class T> struct S final {};
template <class T> struct P {};
template <> struct P<int> final {};
template <class T> struct P<T*> final {};
struct A : S<int> {}; //! error
struct B : P<int> {}; //! error
struct D : P<char*> {}; //! error
struct E : P<char> {};
