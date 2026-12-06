// CHECKS: live-2 live-2-2 live-0 live-2-3 live-0-2 live
#include "../coverage-checks.h"
// #2146: a variant member can have a nontrivial copy constructor and assignment
// ([class.union.general]). The union's own copy operations are then deleted
// ([class.copy.ctor]/10, [class.copy.assign]/7), so its owner copies the active member itself.
// EXIT: 0
#include <new>

struct Text {
  int* count;
  Text(int* c) noexcept : count(c) { ++*count; }
  Text(const Text& o) noexcept : count(o.count) { ++*count; }
  Text& operator=(const Text& o) {
    count = o.count;
    return *this;
  }
  ~Text() { --*count; }
};

struct Node {
  bool engaged = false;
  union {
    Text value;
  };
  Node() {}
  Node(const Node& o) : engaged(o.engaged) {
    if (engaged) new (&value) Text(o.value);
  }
  ~Node() {
    if (engaged) value.~Text();
  }
};

template <class V> struct Box {
  union {
    V value;
  };
  Box(int* c) : value(c) {}
  Box(const Box& o) : value(o.value) {}
  ~Box() { value.~V(); }
};

union Named {
  Text value;
  long other;
  Named(int* c) noexcept : value(c) {}
  ~Named() {}
};

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int live = 0;
  {
    Node a;
    new (&a.value) Text(&live);
    a.engaged = true;
    Node b(a);
    checks.fail_if("live-2", (live != 2 || b.value.count != &live) ? true : false);
    Node empty;
    Node copy(empty);
    checks.fail_if("live-2-2", (live != 2 || copy.engaged) ? true : false);
  }
  checks.fail_if("live-0", (live != 0) ? true : false);
  {
    Box<Text> a(&live);
    Box<Text> b(a);
    checks.fail_if("live-2-3", (live != 2) ? true : false);
  }
  checks.fail_if("live-0-2", (live != 0) ? true : false);
  Named n(&live);
  n.value.~Text();
  const int final_status = live;
  checks.check("live", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
