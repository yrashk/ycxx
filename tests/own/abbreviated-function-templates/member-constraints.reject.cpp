// A member template's type-constraints are part of its identity ([temp.over.link]/6, #286): the
// same ones redeclare it, and a definition outside the class needs a declaration with them.
template <class T> concept Small = sizeof(T) <= 4;
struct S {
  template <Small T> int f(T);
  template <Small T> int f(T);  //! error
  int g(Small auto);
  int g(Small auto);  //! error
  template <class T> int h(T);
  int k(auto);
};
template <Small T> int S::h(T) { return 1; }  //! error
int S::k(Small auto) { return 1; }  //! error
template <class C> struct W {
  int f(auto);
};
template <class C> int W<C>::f(Small auto) { return 1; }  //! error
