// CHECKS: destroyed-0 destroyed-1 destroyed-11 destroyed-111
#include "../coverage-checks.h"
// #1417 [class.dtor], [over.match.best.general], [temp.constr.order]: prospective
// destructors; at the end of the class definition overload resolution selects the
// destructor, preferring the more constrained satisfied one. Which one ran is observed
// through its side effects.
int destroyed = 0;

template<class T> concept Small = sizeof(T) <= 2;

template<class T>
struct Res {
  T v;
  ~Res() requires Small<T> = default;
  ~Res() { ++destroyed; }
};

template<class T>
struct Tagged {
  T v;
  ~Tagged() requires Small<T> { destroyed += 10; }
  ~Tagged() requires (!Small<T>) { destroyed += 100; }
};

void scope_small() { Res<char> r{'a'}; (void)r; }
void scope_big() { Res<long long> r{1}; (void)r; }
void tagged_small() { Tagged<short> t{1}; (void)t; }
void tagged_big() { Tagged<int> t{1}; (void)t; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  scope_small();
  checks.fail_if("destroyed-0", (destroyed != 0) ? true : false);
  scope_big();
  checks.fail_if("destroyed-1", (destroyed != 1) ? true : false);
  tagged_small();
  checks.fail_if("destroyed-11", (destroyed != 11) ? true : false);
  tagged_big();
  checks.fail_if("destroyed-111", (destroyed != 111) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
