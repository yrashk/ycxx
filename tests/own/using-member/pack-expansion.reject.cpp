// #2587: a using-declarator's pack expansion must name a pack, and a pack must be expanded
// ([temp.variadic]/5); each element is checked as a using-declarator ([namespace.udecl]/3).
struct A { int f(int) { return 1; } };
struct B { int f(long) { return 2; } };

struct NoPack : A {
  using A::f...; //! error
};

template <class... Bs> struct Unexpanded : Bs... {
  using Bs::f; //! error
};

// Checked for each element when the class is instantiated.
template <class... Bs> struct NotABase {
  using Bs::f...; //! error
};
NotABase<A, B> not_a_base;
