// CHECKS: twice counter
#include "../coverage-checks.h"
// #256: a use before the definition outside the class instantiates it at the end of the
// translation unit ([temp.point]/7); an explicit specialization replaces it for its arguments
// ([temp.expl.spec]).
// EXIT: 0
template <class T> struct Counter {
  static int count;
  static void bump() { ++count; }
};
int twice() {
  Counter<int>::bump();
  Counter<int>::bump();
  return Counter<int>::count;
}
template <class T> int Counter<T>::count = 40;
template <> int Counter<char>::count = 1;
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Counter<char>::bump();
  checks.check("twice", bool(twice() == 42));
  checks.check("counter", bool(Counter<char>::count == 2));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
