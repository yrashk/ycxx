// CHECKS: fwd-42 i-value fwd-5 fwd-7 fkind-1 fkind-2 fkind-1-2 poke fwd-9 fwd-42-2
#include "../coverage-checks.h"
// ζ f1 (#88): a forwarding reference T&&: from an lvalue T is deduced as an lvalue reference
// (int&, const int&, Box&) and the parameter collapses to an lvalue reference; from an rvalue T
// is the plain type; an explicit T = int makes it an rvalue reference, T = int& collapses
// ([temp.deduct.call], [dcl.ref]).
// EXIT: 0
int id(int*) { return 1; }
int id(const int*) { return 2; }

struct Box {
  int v;
};

// T y = x: a reference to the argument when T is a reference type, else a copy.
template<class T>
int fwd(T&& x) {
  T y = x;
  y = 42;
  return x;
}

template<class T>
int fkind(T&& x) { return id(&x); }

template<class T>
int poke(T&& b) {
  T alias = b;
  alias.v = alias.v + 1;
  return b.v;
}

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  int i = 1;
  checks.fail_if("fwd-42", (fwd(i) != 42) ? true : false);
  checks.fail_if("i-value", (i != 42) ? true : false);
  checks.fail_if("fwd-5", (fwd(5) != 5) ? true : false);
  int j = 7;
  checks.fail_if("fwd-7", (fwd(j + 0) != 7 || j != 7) ? true : false);
  const int ci = 3;
  checks.fail_if("fkind-1", (fkind(i) != 1) ? true : false);
  checks.fail_if("fkind-2", (fkind(ci) != 2) ? true : false);
  checks.fail_if("fkind-1-2", (fkind(8) != 1) ? true : false);
  Box b{10};
  checks.fail_if("poke", (poke(b) != 11 || b.v != 11) ? true : false);
  checks.fail_if("fwd-9", (fwd<int>(9) != 9) ? true : false);
  int k = 2;
  checks.fail_if("fwd-42-2", (fwd<int&>(k) != 42 || k != 42) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
