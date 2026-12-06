// CHECKS: explicit-nontype explicit-negative-nontype explicit-narrow-type explicit-int-type
// CHECKS: partial-deduction narrow-return-type ordinary-call-operator explicit-call-template
// CHECKS: empty-template-list dependent-pointer-call
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: the function call operator template of a template lambda can be named
// with explicit template arguments, including a non-type template parameter that no function
// parameter deduces ([expr.prim.lambda.closure], [temp.arg.explicit], [temp.names]).
struct Callable {
  int operator()(int n) const { return n - 1; }
  template<class T> int operator()(T n) const { return n + 1; }
};

template<class F> int through_pointer(const F* f) {
  return f->template operator()<5>();
}

using Coverage = ycxx_test::Checks<10>;

int exercise(Coverage& checks) {
  auto get = []<int N>() { return N; };
  checks.check("explicit-nontype", !(get.template operator()<3>() != 3));
  checks.check("explicit-negative-nontype", !(get.operator()<-7>() != -7));
  auto conv = []<class T>(long v) { return static_cast<T>(v) + 0; };
  checks.check("explicit-narrow-type", !(conv.template operator()<char>(321L) != static_cast<char>(321L) + 0));
  checks.check("explicit-int-type", !(conv.template operator()<int>(321L) != 321));
  auto partly = []<class T, class U>(U u) { return static_cast<T>(u); };
  checks.check("partial-deduction", !(partly.template operator()<long>(5) != 5L));
  checks.check("narrow-return-type", !(sizeof(partly.template operator()<char>(5)) != 1));
  const Callable f{};
  checks.check("ordinary-call-operator", !(f.operator()(3) != 2));
  checks.check("explicit-call-template", !(f.operator()<int>(3) != 4));
  checks.check("empty-template-list", !(f.template operator()<>(3) != 4));
  checks.check("dependent-pointer-call", !(through_pointer(&get) != 5));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
