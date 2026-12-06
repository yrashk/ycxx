// CHECKS: one truthy static-cast-one-argc static-cast-zero static-cast-one-bool
#include "../coverage-checks.h"
// [temp.inst]/3, [class.conv.fct]/4, [over.match.conv]/1.1: an explicit conversion function
// declared in a class template is instantiated with the class and keeps its explicit-specifier.
template <class T> struct Box {
  T v;
  explicit operator bool() const { return v != T(0); }
  explicit operator T() const { return v + T(1); }
};

template <class T> bool truthy(const Box<T>& b) { return b ? true : false; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks, int argc, char**) {
  Box<int> one{argc};
  Box<long> zero{argc - 1L};
  checks.fail_if("one", (!one || zero) ? true : false);
  checks.fail_if("truthy", (!truthy(one) || truthy(zero)) ? true : false);
  if (checks.fail_if("static-cast-one-argc", (static_cast<int>(one) != argc + 1) ? true : false))
    return 3;
  if (checks.fail_if("static-cast-zero", (static_cast<long>(zero) != argc) ? true : false))
    return 4;
  checks.fail_if("static-cast-one-bool", (!static_cast<bool>(one)) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
