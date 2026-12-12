// #3742: without a capture-default, a generic lambda does not capture `this` for a dependent call
// of a non-static member function template, so its specialization cannot call it
// ([expr.prim.lambda.capture]/8, [class.mfct.non.static]/2).
#include <type_traits>

struct V {
  int got = 0;
  template <unsigned long I> void construct(int x) { got = int(I) + x; }
  void from(int x) { auto f = [x](auto i) { construct<i>(x); }; f(std::integral_constant<unsigned long, 2>{}); } //! error
};

int main() { V v; v.from(1); return 0; }
