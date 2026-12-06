// CHECKS: ok array-ok
#include "../coverage-checks.h"
// [expr.new], [expr.delete]: floating-point objects and arrays, ordinary and placement, as
// std::vector<double> needs for its elements (#293, #329).
#include <new>
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  double d = 0;
  float f = 0;
  ::new (static_cast<void*>(&d)) double(1.5);
  ::new (static_cast<void*>(&f)) float(2.5f);
  double* h = new double(3.5);
  float* g = new float{4.5f};
  long double* l = new long double(5.5L);
  double* z = new double();
  double* array = new double[3];
  array[2] = 6.5;
  const bool ok = d == 1.5 && f == 2.5f && *h == 3.5 && *g == 4.5f && *l == 5.5L && *z == 0.0;
  delete h;
  delete g;
  delete l;
  delete z;
  const bool array_ok = array[2] == 6.5;
  delete[] array;
  checks.check("ok", bool(ok));
  checks.check("array-ok", bool(array_ok));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
