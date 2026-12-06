// CHECKS: a-sum get b g-peek a-t
#include "../coverage-checks.h"
// #119: where private members may be named ([class.access]/1–2, [class.friend]): in member
// functions, inline or defined outside the class, static member functions, default member
// initializers and static data members' initializers, a friend function declared before its
// definition, a friend class (named before it is declared), and another class's member function
// made a friend.
// EXIT: 0
class A;
struct G { int peek(A& a); };
class A {
  int x = 4;
  static const int k = 3;
  int y = k + 1;
  int twice() const { return x * 2; }
  A(int v) : x(v) {}
  friend int get(const A&);
  friend class B;
  friend int G::peek(A&);
public:
  A() {}
  int sum() const;
  static A make(int v) { return A(v); }
  static const int t;
};
const int A::t = k + 2;
int A::sum() const { return twice() + y; }
int get(const A& a) { return a.x; }
class B {
public:
  int g(A& a) { return a.x + A::k; }
};
int G::peek(A& a) { return a.y; }
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  A a = A::make(5);
  checks.fail_if("a-sum", (a.sum() != 14) ? true : false);
  checks.fail_if("get", (get(a) != 5) ? true : false);
  checks.fail_if("b", (B().g(a) != 8) ? true : false);
  G g;
  checks.fail_if("g-peek", (g.peek(a) != 4) ? true : false);
  checks.fail_if("a-t", (A::t != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
