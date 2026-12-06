// #308: an inherited explicit constructor is explicit in the derived class too, so
// copy-initialization cannot use it ([over.match.copy]/1.1, [namespace.udecl]/3).
struct A {
  explicit A(int);
};
struct D : A {
  using A::A;
};
D d = 1; //! error
