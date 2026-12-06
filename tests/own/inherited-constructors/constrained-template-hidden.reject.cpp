// #308: a derived constructor template with the same template-head, constraints and
// parameter-type-list hides the inherited one ([namespace.udecl]/11), whatever their default
// arguments: `A(T, int = 0)` is no candidate, and the derived one needs two arguments.
template <class T> concept Small = sizeof(T) <= 4;

struct A {
  template <Small T> A(T, int = 0);
};
struct D : A {
  using A::A;
  template <Small T> D(T, int);
};
D d(1); //! error

struct B {
  template <class T> requires (sizeof(T) <= 4) B(T, int = 0);
};
struct E : B {
  using B::B;
  template <class T> requires (sizeof(T) <= 4) E(T, int);
};
E e(1); //! error
