// CHECKS: results peer-check
#include "../coverage-checks.h"
// #3745: a generic lambda's closure type as a template argument of a member template of a class
// template specialization. Its <lambda-sig> writes the lambda's parameters relative to the
// member template's own template-head (Itanium C++ ABI §5.1.8), and they share substitutions
// with the member template's parameters of the same spelling, as Clang and GCC write them. The
// peer, compiled by Clang, calls the specializations by those names.
// PEER: closure-member-template-args-peer.cpp
template<class T> struct V {
  T base;
  template<class F> auto visit(F&& f) { return f(base); }
  template<class F> auto visit_ref(const F& f) { return f(base); }
  template<class A, class F> auto visit_two(A a, F f) { return f(a, &a); }
  template<class... F> auto visit_all(F... f) { return (f(base) + ...); }
};
inline int run() {
  V<int> v{1};
  int r = v.visit([](auto&& x) { return x + 1; });
  r += v.visit_ref([](const auto& x) { return x + 2; });
  r += v.visit_two(3, [](auto x, auto* p) { return x + *p; });
  r += v.visit_all([](auto... x) { return (x + ... + 0); }, [](int x) { return x * 4; });
  return r;
}
int peer_check();
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.check("results", run() == 2 + 3 + 6 + 5);
  const int final_status = peer_check();
  checks.check("peer-check", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
