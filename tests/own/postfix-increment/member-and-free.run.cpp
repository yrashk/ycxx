// CHECKS: member-inc member-dec free-inc free-dec friend-inc enum-inc base-inc prefix-kept int-zero builtin
#include "../coverage-checks.h"
// #3215: `x++` and `x--` on a class or enumeration operand call `operator++(int)` and
// `operator--(int)` with the argument 0 ([over.inc]/1), found as members, as non-members by
// ordinary lookup, and as friends by argument-dependent lookup ([over.match.oper]/3). The prefix
// forms still select the one-parameter overloads, and scalar operands keep the built-in operators
// ([expr.post.incr]).
// EXIT: 0

struct Member {
  int v = 0;
  int pre = 0;
  int seen = -1;
  Member& operator++() { ++v; ++pre; return *this; }
  Member operator++(int n) { seen = n; Member old = *this; ++v; return old; }
  Member operator--(int) { Member old = *this; --v; return old; }
};

namespace ns {
struct Free { int v = 0; };
Free operator++(Free& f, int) { Free old = f; f.v += 10; return old; }
Free operator--(Free& f, int) { Free old = f; f.v -= 10; return old; }

struct Friend {
  int v = 0;
  friend Friend operator++(Friend& f, int) { Friend old = f; f.v += 3; return old; }
};
}  // namespace ns

enum Color { red, green, blue };
Color operator++(Color& c, int) { Color old = c; c = Color(c + 1); return old; }

struct Base {
  int v = 0;
  int operator++(int) { return v++; }
};
struct Derived : Base {};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  Member m;
  Member old = m++;
  checks.fail_if("member-inc", (old.v != 0 || m.v != 1 || m.pre != 0) ? true : false);
  old = m--;
  checks.fail_if("member-dec", (old.v != 1 || m.v != 0) ? true : false);
  ns::Free f;
  ns::Free fo = f++;
  checks.fail_if("free-inc", (fo.v != 0 || f.v != 10) ? true : false);
  fo = f--;
  checks.fail_if("free-dec", (fo.v != 10 || f.v != 0) ? true : false);
  ns::Friend g;
  g++;
  checks.fail_if("friend-inc", (g.v != 3) ? true : false);
  Color c = red;
  Color co = c++;
  checks.fail_if("enum-inc", (co != red || c != green) ? true : false);
  Derived d;
  int dv = d++;
  checks.fail_if("base-inc", (dv != 0 || d.v != 1) ? true : false);
  ++m;
  checks.fail_if("prefix-kept", (m.pre != 1 || m.v != 1) ? true : false);
  m.seen = -1;
  m++;
  checks.fail_if("int-zero", (m.seen != 0) ? true : false);
  int i = 5;
  int j = i++;
  int* p = &i;
  int* q = p--;
  checks.fail_if("builtin", (j != 5 || i != 6 || q != &i || p + 1 != &i) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
