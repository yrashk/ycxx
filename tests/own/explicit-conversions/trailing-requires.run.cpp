// CHECKS: mutable-one const-one
#include "../coverage-checks.h"
// [dcl.decl.general]/1,4, [over.match.viable]/3, [over.match.conv]/1.1: an explicit conversion
// function of a class template may have a trailing requires-clause; an unsatisfied one leaves
// the other candidate.
template <class T> struct Range {
  T size;
  constexpr explicit operator bool()
    requires requires(T t) { t == 0; }
  {
    return size != 0;
  }
  constexpr explicit operator bool() const
    requires(sizeof(T) > 0)
  {
    return size > 1;
  }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char**) {
  Range<int> mutable_one{argc};
  const Range<int> const_one{argc};
  checks.fail_if("mutable-one", (!mutable_one) ? true : false);  // the non-const overload: size != 0
  checks.fail_if("const-one", (const_one) ? true : false);     // the const overload: size > 1
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
