// CHECKS: b-f pb-f arena-nodes-0-kind picker-pick-1 picker-pick-2 picker-keep picker-put
// CHECKS: picker-self box-value
#include "../coverage-checks.h"
// A braced-init-list argument of a member function call copy-list-initializes its parameter
// ([expr.call]/7), ranked by [over.ics.list]: a named member, `operator[]` ([over.sub]),
// `operator()` ([over.call]), through `->`, a designated list ([dcl.init.aggr]), overloads, a
// member template whose other arguments deduce ([temp.deduct.call]/1), a class template's member
// and an explicit object member function (#1786).
struct P { int a, b; };
struct Node { int kind = 0; int a = -1; };

struct B {
  int f(P p) const { return p.a; }
  int operator[](P p) const { return p.b; }
  int operator()(P p) const { return p.a + p.b; }
};

struct Arena {
  Node nodes[4];
  int size = 0;
  int add(Node n) { nodes[size] = n; return size++; }
};

struct Picker {
  int pick(P) { return 1; }
  int pick(long) { return 2; }
  int keep(const P&) { return 3; }
  int keep(P&&) { return 4; }
  template <class T> int put(T t, P p) { return int(t) + p.a + p.b; }
  int self(this const Picker&, P p) { return p.a * p.b; }
};

template <class T> struct Box {
  T value{};
  void set(P p) { value = T(p.a - p.b); }
};

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  B b;
  checks.fail_if("b-f", (b.f({3, 4}) + b[{3, 4}] + b({3, 4}) != 14) ? true : false);
  const B* pb = &b;
  checks.fail_if("pb-f", (pb->f({5, 6}) != 5 || (*pb)[{5, 6}] != 6) ? true : false);
  Arena arena;
  arena.add({.kind = 2, .a = 3});
  arena.add({.a = 7});
  checks.fail_if("arena-nodes-0-kind", (arena.nodes[0].kind != 2 || arena.nodes[0].a != 3 || arena.nodes[1].kind != 0 || arena.nodes[1].a != 7) ? true : false);
  Picker picker;
  checks.fail_if("picker-pick-1", (picker.pick({1, 2}) != 1) ? true : false);
  checks.fail_if("picker-pick-2", (picker.pick({7}) != 2) ? true : false);
  checks.fail_if("picker-keep", (picker.keep({1, 2}) != 4) ? true : false);
  checks.fail_if("picker-put", (picker.put(1, {2, 3}) != 6 || picker.put(1.5, {}) != 1) ? true : false);
  checks.fail_if("picker-self", (picker.self({6, 7}) != 42) ? true : false);
  Box<long> box;
  box.set({9, 4});
  checks.fail_if("box-value", (box.value != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
