// CHECKS: use-5 use-5-2 made-103 made-0
#include "../../coverage-checks.h"
// #1614 [temp.inst], [expr.prim.lambda.closure], [expr.const]
// A closure from a function template's body passed to a constexpr function template, outside
// `if consteval`: the shape of libycxx's use_facet and __raise_with. Checking whether the callee's
// specialization is an immediate function while reading the uninstantiated body must not make
// the pattern's closure a native root; each specialization's own closure is emitted.
int handled;

template <class Make>
constexpr int raise_with(int kind, Make&& make) {
  handled = kind;
  return kind > 1 ? static_cast<Make&&>(make)() : 0;
}

template <class Facet>
const Facet& use(const Facet* p, int kind) {
  if (p == nullptr || kind > 1) raise_with(kind, [kind] { return kind * 10; });
  return *p;
}

template <class T>
int made(T kind) {
  return raise_with(int(kind), [kind] { return int(kind) + 100; });
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  int x = 5;
  checks.fail_if("use-5", (use(&x, 0) != 5 || handled != 0) ? true : false);
  checks.fail_if("use-5-2", (use(&x, 2) != 5 || handled != 2) ? true : false);
  checks.fail_if("made-103", (made(3) != 103 || handled != 3) ? true : false);
  checks.fail_if("made-0", (made(1L) != 0 || handled != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
