// CHECKS: info-3 info-9 info-42 info-1 info-2 info-6 i-size i-instance
#include "../coverage-checks.h"
// ζ c2 (#88): static member functions of a class template, called through the template-id with
// :: and through an object, using the template parameters but no object ([temp.class],
// [class.static.mfct], [expr.prim.id.qual]).
// EXIT: 0
int id(int*) { return 1; }
int id(long*) { return 2; }

template<class T, int N>
struct Info {
  static int size() { return N; }
  static T twice(T x) { return x + x; }
  static int kind() { T t = 0; return id(&t); }
  static int size_plus(int k) { return size() + k; }
  int instance() const { return size() * 10; }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("info-3", (Info<int, 3>::size() != 3) ? true : false);
  checks.fail_if("info-9", (Info<long, 9>::size() != 9) ? true : false);
  checks.fail_if("info-42", (Info<int, 0>::twice(21) != 42) ? true : false);
  checks.fail_if("info-1", (Info<int, 0>::kind() != 1) ? true : false);
  checks.fail_if("info-2", (Info<long, 0>::kind() != 2) ? true : false);
  checks.fail_if("info-6", (Info<int, 4>::size_plus(2) != 6) ? true : false);
  Info<int, 5> i{};
  checks.fail_if("i-size", (i.size() != 5) ? true : false);
  checks.fail_if("i-instance", (i.instance() != 50) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
