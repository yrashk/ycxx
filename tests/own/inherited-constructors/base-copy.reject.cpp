// #308: a base's copy constructor is not a candidate for one argument
// ([over.match.funcs.general]/9), so a D is not constructed from an A.
struct A {
  A();
};
struct D : A {
  using A::A;
};
void f(const A& a) {
  D d(a); //! error
}
