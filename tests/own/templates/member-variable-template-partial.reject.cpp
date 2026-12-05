// #1594, #2395: an in-class partial specialization needs a static data member template of its
// name declared before it in the same class ([temp.spec.partial.general], [temp.spec.partial.member]).
struct B {
  template <class T> static constexpr int b = 0;
};
struct N : B {
  static constexpr int x = 0;
  template <class T> static constexpr int x<T*> = 1; //! error
  template <class T> static constexpr int u<T*> = 1; //! error
  template <class T> static constexpr int b<T*> = 1; //! error
  template <class T> static constexpr int v = 1;
  template <class T> static constexpr int v<T*> = 2;
  template <class T, class U> static constexpr int v<T, U> = 3; //! error
};
static_assert(N::v<int*> == 2);
