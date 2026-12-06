// CHECKS: cref-kind-12 cref-kind-12-2 cref-kind-12-3 cref-kind-12-4 min-ref-i min-ref-i-2
// CHECKS: min-ref-10 length-4 length-6 total area-of
#include "../coverage-checks.h"
// ζ f1 (#88): deduction for a parameter of type const T&: T = int from an int lvalue, a const
// int lvalue and an rvalue; no array-to-pointer conversion, so T and a non-type parameter are
// deduced from an array's element type and bound; the reference binds to the argument itself
// ([temp.deduct.call], [temp.deduct.type], [dcl.init.ref]).
// EXIT: 0
int id(int*) { return 1; }
int id(const int*) { return 2; }

struct Rect {
  int w;
  int h;
  int area() const { return w * h; }
};

template<class T>
int cref_kind(const T& r) {
  T x = r;
  x = x + 0;
  return id(&x) * 10 + id(&r);
}

template<class T>
const T& min_ref(const T& a, const T& b) {
  if (b < a) return b;
  return a;
}

template<class T, int N>
int length(const T (&)[N]) { return N; }

template<class T, int N>
T total(const T (&a)[N]) {
  T s = 0;
  for (int i = 0; i < N; ++i) s += a[i];
  return s;
}

template<class T>
int area_of(const T& s) { return s.area() + s.w; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  int i = 3;
  const int ci = 5;
  checks.fail_if("cref-kind-12", (cref_kind(i) != 12) ? true : false);
  checks.fail_if("cref-kind-12-2", (cref_kind(ci) != 12) ? true : false);
  checks.fail_if("cref-kind-12-3", (cref_kind(7) != 12) ? true : false);
  checks.fail_if("cref-kind-12-4", (cref_kind(i + 1) != 12) ? true : false);
  int j = 2;
  checks.fail_if("min-ref-i", (&min_ref(i, j) != &j) ? true : false);
  checks.fail_if("min-ref-i-2", (&min_ref(i, ci) != &i) ? true : false);
  checks.fail_if("min-ref-10", (min_ref(10, 20) != 10) ? true : false);
  int arr[4] = {1, 2, 3, 4};
  const char text[6] = {'h', 'e', 'l', 'l', 'o', 0};
  checks.fail_if("length-4", (length(arr) != 4) ? true : false);
  checks.fail_if("length-6", (length(text) != 6) ? true : false);
  checks.fail_if("total", (total(arr) != 10) ? true : false);
  Rect r{3, 4};
  checks.fail_if("area-of", (area_of(r) != 15) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
