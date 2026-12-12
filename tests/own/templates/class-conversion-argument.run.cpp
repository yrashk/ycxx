// CHECKS: integral-constant-parameter local-object prvalue non-constant-object class-template generic-lambda base-conversion
#include "../coverage-checks.h"
// #3742: a template argument of class type for a constant template parameter of a non-class
// type is a converted constant expression ([temp.arg.nontype]/1): the class's conversion
// function converts it ([expr.const]/12, [over.match.conv]). The object itself need not be
// usable in constant expressions when the conversion does not read it ([expr.const]/10), so a
// function parameter of type `std::integral_constant` works, as `std::visit`'s dispatch needs.
// EXIT: 0
#include <type_traits>

template <unsigned long I> int get() { return int(I); }
template <int I> struct G { static constexpr int value = I; };
using One = std::integral_constant<unsigned long, 1>;

// The conversion function does not read the field, so `m` need not be constant.
struct M {
  int v;
  constexpr operator unsigned long() const { return 2; }
};
struct Base {
  constexpr operator int() const { return 3; }
};
struct Derived : Base {};

int from_parameter(One i) { return get<i>(); }
template <class T> int from_template_parameter(T i) { return get<i>() + G<i>::value; }
template <class F> int call(F f) { return f(std::integral_constant<unsigned long, 4>{}); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("integral-constant-parameter", from_parameter(One{}) != 1 || from_template_parameter(One{}) != 2);
  One local;
  checks.fail_if("local-object", get<local>() != 1);
  checks.fail_if("prvalue", get<One{}>() != 1 || G<std::integral_constant<int, 5>{}>::value != 5);
  M m{7};
  checks.fail_if("non-constant-object", get<m>() != 2);
  checks.fail_if("class-template", G<One{}>::value != 1);
  checks.fail_if("generic-lambda", call([](auto i) { return get<i>(); }) != 4);
  checks.fail_if("base-conversion", G<Derived{}>::value != 3);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
