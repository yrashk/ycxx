// CHECKS: i-copy-tag l-copy-tag l-direct-tag l-list-tag
#include "../coverage-checks.h"
// #715: explicit(!same<T, int>) on a class template's constructor is evaluated per specialization; copy-initialization uses it only where it is false ([dcl.fct.spec], [over.match.copy])
// EXIT: 0
template <class A, class B> inline constexpr bool same = false;
template <class A> inline constexpr bool same<A, A> = true;

template <class T> struct W {
    int tag;
    explicit(!same<T, int>) W(int) : tag(1) {}
    W(double) : tag(2) {}
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    W<int> i_copy = 1;
    checks.fail_if("i-copy-tag", (i_copy.tag != 1) ? true : false);
    W<long> l_copy = 1;
    checks.fail_if("l-copy-tag", (l_copy.tag != 2) ? true : false);
    W<long> l_direct(1);
    checks.fail_if("l-direct-tag", (l_direct.tag != 1) ? true : false);
    W<long> l_list{1};
    checks.fail_if("l-list-tag", (l_list.tag != 1) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
