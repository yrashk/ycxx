// CHECKS: sum-10 b-items-0 sum-30 bag-const-begins sum-711
#include "../coverage-checks.h"
// ι (#298): range-based for over a class with no begin/end members: `begin(__range)` and
// `end(__range)` are looked up by argument-dependent lookup only, so the non-member functions in
// the class's namespace are found from a loop outside that namespace ([stmt.ranged]/1.3,
// [basic.lookup.argdep]). A class with a member named neither begin nor end, and a const
// overload chosen for a const range.
// EXIT: 0
namespace bag {
struct Bag {
  int items[3];
  int count;
  Bag() : count(3) {
    items[0] = 2;
    items[1] = 3;
    items[2] = 5;
  }
};

int* begin(Bag& b) { return b.items; }
int* end(Bag& b) { return b.items + b.count; }

int const_begins = 0;
const int* begin(const Bag& b) {
  ++const_begins;
  return b.items;
}
const int* end(const Bag& b) { return b.items + b.count; }

// A class whose begin/end return an iterator declared in another namespace.
struct Pair {
  int first;
  int second;
  int size() const { return 2; }
};
}  // namespace bag

namespace pairs {
struct Walk {
  const bag::Pair* p;
  int i;
  int operator*() const { return i == 0 ? p->first : p->second; }
  Walk& operator++() {
    ++i;
    return *this;
  }
  bool operator!=(const Walk& o) const { return i != o.i; }
};
}  // namespace pairs

namespace bag {
pairs::Walk begin(const Pair& p) { return pairs::Walk{&p, 0}; }
pairs::Walk end(const Pair& p) { return pairs::Walk{&p, p.size()}; }
}  // namespace bag

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  bag::Bag b;
  int sum = 0;
  for (int x : b) sum += x;
  checks.fail_if("sum-10", (sum != 10) ? true : false);

  for (int& x : b) x *= 3;
  checks.fail_if("b-items-0", (b.items[0] != 6 || b.items[2] != 15) ? true : false);

  const bag::Bag& cb = b;
  sum = 0;
  for (auto x : cb) sum += x;
  checks.fail_if("sum-30", (sum != 30) ? true : false);
  checks.fail_if("bag-const-begins", (bag::const_begins != 1) ? true : false);

  bag::Pair p{7, 11};
  sum = 0;
  for (int x : p) sum = sum * 100 + x;
  checks.fail_if("sum-711", (sum != 711) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
