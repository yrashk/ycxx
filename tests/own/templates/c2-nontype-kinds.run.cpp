// CHECKS: t-value f-value z-is-z z-is-a r-total e-total o-at n-at
#include "../coverage-checks.h"
// ζ c2 (#88): non-type template parameters of several integral types (bool, char, unsigned,
// long), alone and mixed with a type parameter in either order, read inside member functions
// ([temp.param], [temp.arg.nontype], [temp.class]).
// EXIT: 0
template<bool B>
struct Flag {
  int value() const { return B ? 1 : 2; }
};

template<char C>
struct Letter {
  bool is(char c) const { return c == C; }
};

template<unsigned N, class T>
struct Repeat {
  T unit;
  T total() const {
    T s = 0;
    for (unsigned i = 0; i < N; ++i) s += unit;
    return s;
  }
};

template<class T, long K>
struct Offset {
  T base;
  T at() const { return base + K; }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Flag<true> t{};
  Flag<false> f{};
  checks.fail_if("t-value", (t.value() != 1) ? true : false);
  checks.fail_if("f-value", (f.value() != 2) ? true : false);
  Letter<'z'> z{};
  checks.fail_if("z-is-z", (!z.is('z')) ? true : false);
  checks.fail_if("z-is-a", (z.is('a')) ? true : false);
  Repeat<3u, int> r{4};
  checks.fail_if("r-total", (r.total() != 12) ? true : false);
  Repeat<0u, long> e{9L};
  checks.fail_if("e-total", (e.total() != 0L) ? true : false);
  Offset<int, -4L> o{10};
  checks.fail_if("o-at", (o.at() != 6) ? true : false);
  Offset<char, 1L> n{'a'};
  checks.fail_if("n-at", (n.at() != 'b') ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
