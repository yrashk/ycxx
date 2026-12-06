// #308: a using-declarator in a class cannot be repeated ([namespace.udecl]/10), also when it
// names a base's constructors.
struct A {
  A(int);
};
struct D : A {
  using A::A;
  using A::A; //! error
};
