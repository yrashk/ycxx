// CHECKS: read-1 b-v read-20 a-v-10 l-v lp-v address a-v-3
#include "../coverage-checks.h"
// ζ c2 (#88): a template-id names a type wherever a type can appear: a variable, a parameter by
// reference and by pointer, a pointer variable, a reference variable, and the return type (a
// reference or a pointer) of ordinary functions ([temp.names], [temp.class], [dcl.ref],
// [dcl.ptr]).
// EXIT: 0
template<class T>
struct Box {
  T v;
};

int read(const Box<int>& b) { return b.v; }
void write(Box<int>& b, int x) { b.v = x; }
void bump(Box<long>* p) { p->v += 1; }
Box<int>& pick(Box<int>& a, Box<int>& b, bool first) { return first ? a : b; }
Box<char>* address(Box<char>& c) { return &c; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Box<int> a{1};
  Box<int> b{2};
  checks.fail_if("read-1", (read(a) != 1) ? true : false);
  write(b, 20);
  checks.fail_if("b-v", (b.v != 20) ? true : false);
  checks.fail_if("read-20", (read(pick(a, b, false)) != 20) ? true : false);
  pick(a, b, true).v = 10;
  checks.fail_if("a-v-10", (a.v != 10) ? true : false);
  Box<long> l{100L};
  bump(&l);
  checks.fail_if("l-v", (l.v != 101L) ? true : false);
  Box<long>* lp = &l;
  bump(lp);
  checks.fail_if("lp-v", (lp->v != 102L) ? true : false);
  Box<char> c{'m'};
  checks.fail_if("address", (address(c)->v != 'm') ? true : false);
  Box<int>& r = a;
  r.v = 3;
  checks.fail_if("a-v-3", (a.v != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
