// CHECKS: same-copy-tag other-copy-tag other-direct-tag take-1 take-2 give s-same-tag s-other-tag
// CHECKS: s-direct-tag
#include "../coverage-checks.h"
// #715: after deduction an explicit specialization is removed from copy-initialization, which then falls back to a converting constructor; direct-initialization keeps it ([over.match.funcs.general], [over.match.copy])
// EXIT: 0
template <class A, class B> inline constexpr bool same = false;
template <class A> inline constexpr bool same<A, A> = true;

template <class T> struct Opt {
    int tag;
    template <class U> explicit(!same<U, T>) Opt(U) : tag(1) {}
    Opt(double) : tag(2) {}
};

struct S {
    int tag;
    template <class U> explicit(!same<U, int>) S(U) : tag(1) {}
    S(double) : tag(2) {}
};

int take(Opt<int> o) { return o.tag; }
Opt<int> give() { return 1L; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
    Opt<int> same_copy = 1;
    checks.fail_if("same-copy-tag", (same_copy.tag != 1) ? true : false);
    Opt<int> other_copy = 1L;
    checks.fail_if("other-copy-tag", (other_copy.tag != 2) ? true : false);
    Opt<int> other_direct(1L);
    checks.fail_if("other-direct-tag", (other_direct.tag != 1) ? true : false);
    checks.fail_if("take-1", (take(1) != 1) ? true : false);
    checks.fail_if("take-2", (take(1L) != 2) ? true : false);
    checks.fail_if("give", (give().tag != 2) ? true : false);
    S s_same = 1;
    checks.fail_if("s-same-tag", (s_same.tag != 1) ? true : false);
    S s_other = 'c';
    checks.fail_if("s-other-tag", (s_other.tag != 2) ? true : false);
    S s_direct('c');
    checks.fail_if("s-direct-tag", (s_direct.tag != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
