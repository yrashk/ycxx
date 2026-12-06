// #308: the inheriting constructor initializes the other members as a defaulted default
// constructor would; a member with no default constructor makes using it an error
// ([class.inhctor.init]/1, [class.default.ctor]/2). GCC also reports the reason at the
// using-declarator, so both are on the line of the use.
struct M {
  M(int);
};
struct A {
  A(int);
};
struct D : A { using A::A; M m; }; void f() { D d(1); } //! error
