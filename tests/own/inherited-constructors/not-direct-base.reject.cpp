// #308: a using-declarator that names constructors names those of a direct base
// ([namespace.udecl]/3).
struct A {
  A(int) {}
};
struct B : A {
  using A::A;
};
struct C : B {
  using A::A; //! error
};
