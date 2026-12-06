// CHECKS: s-direct-tag s-copied-tag w-direct-tag w-copied-tag take
#include "../coverage-checks.h"
// #715: copy-initialization skips an explicit constructor template and uses a converting constructor; direct-initialization picks the exact template specialization ([over.match.copy], [over.match.funcs.general])
// EXIT: 0
struct S {
    int tag;
    template <class U> explicit S(U) : tag(1) {}
    S(long) : tag(2) {}
};

template <class T> struct W {
    int tag;
    template <class U> explicit W(U) : tag(1) {}
    W(long) : tag(2) {}
};

int take(W<char> w) { return w.tag; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    S s_direct(1);
    checks.fail_if("s-direct-tag", (s_direct.tag != 1) ? true : false);
    S s_copied = 1;
    checks.fail_if("s-copied-tag", (s_copied.tag != 2) ? true : false);
    W<char> w_direct{1};
    checks.fail_if("w-direct-tag", (w_direct.tag != 1) ? true : false);
    W<char> w_copied = 1;
    checks.fail_if("w-copied-tag", (w_copied.tag != 2) ? true : false);
    checks.fail_if("take", (take(1) != 2) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
