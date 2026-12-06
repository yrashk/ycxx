// CHECKS: typedef-name-template template-with-ordinary ordinary-with-template
#include "../coverage-checks.h"
// #308: a base's constructor templates are inherited too, each specialization deduction gives
// being a candidate as though it were the derived class's ([namespace.udecl]/3,
// [over.match.funcs.general]/8). The shape of libycxx's `__adaptor_closure`, which inherits
// `__partial_wrapper`'s tagged constructor through a member typedef-name
// (`ycxx/core/ranges_adaptor.hpp`).
struct init_t {};
template <bool Front, class F, class... Bound> struct partial {
  F f;
  int bound;
  template <class G, class... A>
  constexpr partial(init_t, G&& g, A&&... a) : f(static_cast<G&&>(g)), bound((0 + ... + int(a))) {}
};
template <class F, class... Bound> struct closure : partial<false, F, Bound...> {
  using wrapper = partial<false, F, Bound...>;
  using wrapper::wrapper;
  constexpr int call(int r) const { return this->f(r) + this->bound; }
};
struct twice {
  constexpr int operator()(int x) const { return 2 * x; }
};

// A non-template base with a constructor template and an ordinary constructor.
struct P {
  int v;
  template <class U> P(U* p, U q) : v(int(*p) + int(q)) {}
  P(int t) : v(t) {}
};
struct Q : P {
  using P::P;
  int m = 5;
};

static_assert(closure<twice, int, int>(init_t{}, twice{}, 1, 2).call(10) == 23);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  closure<twice, int> c(init_t{}, twice{}, 4);
  checks.fail_if("typedef-name-template", c.call(1) != 6);
  int x = 2;
  Q a(&x, 3);
  checks.fail_if("template-with-ordinary", a.v != 5 || a.m != 5);
  Q b(1);
  checks.fail_if("ordinary-with-template", b.v != 1 || b.m != 5);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
