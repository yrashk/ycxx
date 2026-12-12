// CHECKS: ints strings decay counted-in-body counted-after template break nested
#include "../coverage-checks.h"
// #3717: a braced-init-list as the for-range-initializer. `auto&& __range = {…}` deduces
// std::initializer_list<U> from the elements ([stmt.ranged]/1, [dcl.type.auto.deduct]/2.1), and
// the reference extends the list and its backing array to the end of the loop
// ([dcl.init.list]/6, [class.temporary]/6).
// EXIT: 0
#include <initializer_list>

int alive = 0;
int destroyed = 0;

struct Counted {
  int v;
  Counted(int x) : v(x) { ++alive; }
  Counted(const Counted& o) : v(o.v) { ++alive; }
  ~Counted() {
    --alive;
    ++destroyed;
  }
};

int length(const char* s) {
  int n = 0;
  while (s[n]) ++n;
  return n;
}

template <class T> T total() {
  T s{};
  for (T x : {T(1), T(2), T(3)}) s += x;
  return s;
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int s = 0;
  for (int x : {1, 2, 3}) s += x;
  checks.fail_if("ints", s != 6);

  int chars = 0;
  for (const char* w : {"the", "cat", "sat"}) chars += length(w);
  checks.fail_if("strings", chars != 9);

  // The elements deduce U as `auto` does: an array decays to a pointer.
  const char a[] = "ab";
  const char b[] = "cde";
  int decayed = 0;
  for (auto p : {a, b}) decayed += length(p);
  checks.fail_if("decay", decayed != 5);

  bool live = true;
  int sum = 0;
  for (const Counted& c : {Counted(4), Counted(5)}) {
    live = live && alive == 2;
    sum += c.v;
  }
  checks.fail_if("counted-in-body", !live || sum != 9);
  checks.fail_if("counted-after", alive != 0 || destroyed != 2);

  checks.fail_if("template", total<int>() != 6 || total<long>() != 6);

  int seen = 0;
  for (int x : {7, 8, 9}) {
    if (x == 9) break;
    seen += x;
  }
  checks.fail_if("break", seen != 15);

  int product = 0;
  for (int x : {1, 2})
    for (int y : {10, 20}) product += x * y;
  checks.fail_if("nested", product != 90);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
