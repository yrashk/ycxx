// CHECKS: copy-list const-ref forwarding counted-scope template
#include "../coverage-checks.h"
// #3717, #286: `auto x = {…}` deduces std::initializer_list<U> from the elements
// ([dcl.type.auto.deduct]/2.1, [temp.deduct.call]/1). The backing array lives as long as the
// variable ([dcl.init.list]/6).
// EXIT: 0
#include <initializer_list>

int alive = 0;

struct Counted {
  int v;
  Counted(int x) : v(x) { ++alive; }
  Counted(const Counted& o) : v(o.v) { ++alive; }
  ~Counted() { --alive; }
};

template <class T> int count_of(T a, T b) {
  auto il = {a, b, a};
  return int(il.size());
}

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  auto il = {5, 6};
  checks.fail_if("copy-list", il.size() != 2 || *(il.end() - 1) != 6 || il.begin()[0] != 5);

  const auto& r = {1L, 2L, 3L};
  long s = 0;
  for (long x : r) s += x;
  checks.fail_if("const-ref", s != 6 || r.size() != 3);

  auto&& f = {'a', 'b'};
  checks.fail_if("forwarding", f.size() != 2 || *f.begin() != 'a');

  bool live = false;
  {
    auto cs = {Counted(1), Counted(2), Counted(3)};
    int sum = 0;
    for (const Counted& c : cs) sum += c.v;
    live = alive == 3 && sum == 6;
  }
  checks.fail_if("counted-scope", !live || alive != 0);

  checks.fail_if("template", count_of(1, 2) != 3 || count_of(1.5, 2.5) != 3);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
