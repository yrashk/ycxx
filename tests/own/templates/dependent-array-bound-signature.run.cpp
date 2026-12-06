// CHECKS: plus-one own-size-1 own-size-int halves pick-1 pick-2
#include "../coverage-checks.h"
// #1191 [dcl.array]/1, [temp.dep.constexpr]/2-3, [temp.deduct.type]/5
// A function template's parameter may have an array bound that is a value-dependent expression
// other than a parameter. The bound is a non-deduced context: the element type or an explicit
// argument determines the parameters, and substitution checks the bound against the argument.
template <int M> int plus_one(int (&a)[M + 1]) { return M + a[M]; }

template <class T> int own_size(T (&a)[sizeof(T)]) { return int(sizeof(a)); }

template <class T> int halves(const T (&a)[sizeof(T) / 2]) { return int(sizeof(a) / sizeof(T)); }

// The bound's expression is part of the signature: these are two templates ([temp.over.link]/5).
template <int M> int pick(int (&)[M + 1]) { return 1; }
template <int M> int pick(int (&)[M * 2]) { return 2; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int four[4] = {0, 0, 0, 9};
  checks.fail_if("plus-one", (plus_one<3>(four) != 12) ? true : false);
  char one[1]{};
  checks.fail_if("own-size-1", (own_size(one) != 1) ? true : false);
  int ints[sizeof(int)]{};
  checks.fail_if("own-size-int", (own_size(ints) != int(sizeof(ints))) ? true : false);
  const long ls[sizeof(long) / 2]{};
  checks.fail_if("halves", (halves(ls) != int(sizeof(long) / 2)) ? true : false);
  int five[5]{};
  checks.fail_if("pick-1", (pick<4>(five) != 1) ? true : false);
  int six[6]{};
  checks.fail_if("pick-2", (pick<3>(six) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
