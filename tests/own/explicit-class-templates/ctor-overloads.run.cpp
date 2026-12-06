// CHECKS: direct-tag list-tag copied-tag take give static-cast
#include "../coverage-checks.h"
// #715: copy-initialization of W<int> skips the explicit W(T) and uses the converting W(long); direct-initialization picks the exact W(T) ([over.match.copy], [over.match.ctor])
// EXIT: 0
template <class T> struct W {
    int tag;
    explicit W(T) : tag(1) {}
    W(long) : tag(2) {}
};

int take(W<int> w) { return w.tag; }
W<int> give() { return 7; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    W<int> direct(1);
    checks.fail_if("direct-tag", (direct.tag != 1) ? true : false);
    W<int> list{1};
    checks.fail_if("list-tag", (list.tag != 1) ? true : false);
    W<int> copied = 1;
    checks.fail_if("copied-tag", (copied.tag != 2) ? true : false);
    checks.fail_if("take", (take(1) != 2) ? true : false);
    checks.fail_if("give", (give().tag != 2) ? true : false);
    checks.fail_if("static-cast", (static_cast<W<int>>(1).tag != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
