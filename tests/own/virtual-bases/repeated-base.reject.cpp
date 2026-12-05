// #2511 [class.base.init]/2: a mem-initializer-id that names both a direct nonvirtual base and an
// inherited virtual base is ill-formed. Naming the virtual base through the class that inherits
// it, or the intermediate base itself, is not.
struct A {
  int a;
  A(int v = 1) : a(v) {}
};
struct B : virtual A {};
struct D : A, B {
  D() : A(5) {} //! error
};
struct E : A, B {
  E(int) : B() {}
};
struct F : D {
  F() : A(2) {}  // `F`'s only `A` initializer is its virtual base; the direct one belongs to `D`
};
