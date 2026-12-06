// CHECKS: moves-0 moves-1 moves-1-2
#include "../coverage-checks.h"
// #1417 [class.copy.ctor], [special], [over.match.viable], [class.prop]: a move constructor
// family: a constrained `= default` one and a constrained user-provided one. When neither is
// satisfied there is still no implicit move constructor (both are user-declared), so an
// rvalue binds to the copy constructor.
int moves = 0;
int copies = 0;

template<class T> concept Small = sizeof(T) <= 2;
template<class T> concept Medium = sizeof(T) > 2 && sizeof(T) <= 4;

template<class T>
struct M {
  T value;
  M(T v) : value(v) {}
  M(const M& o) : value(o.value) { ++copies; }
  M(M&&) requires Small<T> = default;
  M(M&& o) requires Medium<T> : value(o.value) { ++moves; }
};

template<class T> T&& move(T& t) { return static_cast<T&&>(t); }


using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  M<char> a('x');
  M<char> b(move(a));
  checks.fail_if("moves-0", (moves != 0 || copies != 0 || b.value != 'x') ? true : false);

  M<int> c(4);
  M<int> d(move(c));
  checks.fail_if("moves-1", (moves != 1 || copies != 0 || d.value != 4) ? true : false);

  M<long long> e(8);
  M<long long> f(move(e));   // both move constructors unsatisfied: the copy constructor binds
  checks.fail_if("moves-1-2", (moves != 1 || copies != 1 || f.value != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
