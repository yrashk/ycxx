// CHECKS: qsort-cxx qsort-c qsort-lambda qsort-global bsearch-cxx bsearch-c bsearch-const-c atexit at-quick-exit
#include "../coverage-checks.h"
// #3809: <cstdlib> declares qsort, bsearch, atexit and at_quick_exit for a callback of C and of
// C++ language linkage ([cstdlib.syn], [alg.c.library], [support.start.term]). In -fcompat=spec
// the two function types differ ([dcl.link]/1; `function-type-language-linkage` in
// docs/compatibility.toml), so each call below needs its own overload.
#include <cstdlib>
#include <stdlib.h>

using Coverage = ycxx_test::Checks<9>;

static int cxx_compare(const void* a, const void* b) {
  const int x = *static_cast<const int*>(a), y = *static_cast<const int*>(b);
  return (x > y) - (x < y);
}
extern "C" int c_compare(const void* a, const void* b) {
  const int x = *static_cast<const int*>(a), y = *static_cast<const int*>(b);
  return (x > y) - (x < y);
}
static void cxx_handler() {}
extern "C" void c_handler() {}

static bool sorted(const int (&values)[4]) {
  return values[0] == 1 && values[1] == 2 && values[2] == 3 && values[3] == 4;
}

static int exercise(Coverage& checks) {
  int a[4]{4, 2, 3, 1};
  std::qsort(a, 4, sizeof(int), cxx_compare);
  checks.check("qsort-cxx", sorted(a));
  int b[4]{3, 4, 1, 2};
  std::qsort(b, 4, sizeof(int), c_compare);
  checks.check("qsort-c", sorted(b));
  int c[4]{2, 1, 4, 3};
  std::qsort(c, 4, sizeof(int), [](const void* x, const void* y) { return cxx_compare(x, y); });
  checks.check("qsort-lambda", sorted(c));
  int d[4]{4, 3, 2, 1};
  ::qsort(d, 4, sizeof(int), cxx_compare);
  checks.check("qsort-global", sorted(d));

  const int key = 3;
  void* found = std::bsearch(&key, static_cast<void*>(a), 4, sizeof(int), cxx_compare);
  checks.check("bsearch-cxx", found == a + 2);
  found = std::bsearch(&key, static_cast<void*>(a), 4, sizeof(int), c_compare);
  checks.check("bsearch-c", found == a + 2);
  const void* constant = std::bsearch(&key, static_cast<const void*>(a), 4, sizeof(int), c_compare);
  checks.check("bsearch-const-c", constant == a + 2);

  // Registration only. [support.start.term] makes atexit noexcept, but on macOS the Clang oracle's
  // library does not (#3829's CI: the check failed with noexcept, at-quick-exit without passed).
  checks.check("atexit", std::atexit(cxx_handler) == 0 && std::atexit(c_handler) == 0);
  checks.check("at-quick-exit", std::at_quick_exit(cxx_handler) == 0 && std::at_quick_exit(c_handler) == 0);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
