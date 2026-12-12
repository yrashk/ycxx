// [temp.spec.partial.member], [temp.mem]: in-class partial specializations of member class
// templates with a base clause, and in a member class template of a class template.
template<class T> struct Base { static constexpr int value = sizeof(T); };
template<class Outer>
struct Holder {
  template<class T> struct R { static constexpr int value = 1; };
  template<class T> struct R<T*> : Base<Outer> {};
  template<class T> struct R<T&> { Outer o; T* t; static constexpr int value = 7; };
};
static_assert(Holder<long>::R<int*>::value == 8);
static_assert(Holder<char>::R<int*>::value == 1);
static_assert(Holder<char>::R<int&>::value == 7);
static_assert(Holder<char>::R<int>::value == 1);
struct C {
  template<class T> struct R;
  template<class T> struct R<T*> { using type = T; };
};
C::R<int*>::type x = 0;
template<class A> struct Outer2 {
  template<class B> struct In {
    template<class T> struct R { static constexpr int v = 0; };
    template<class T> struct R<T*> { static constexpr int v = sizeof(A) + sizeof(B); };
  };
};
static_assert(Outer2<char>::In<short>::R<int*>::v == 3);
