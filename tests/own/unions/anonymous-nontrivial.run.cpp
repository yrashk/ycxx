// CHECKS: constructed-0 constructed-1 destroyed-1 destroyed-1-2 constructed-2 destroyed-1-3
// CHECKS: constructed-2-2 node-value-value constructed-3 constructed-4 destroyed-3
#include "../coverage-checks.h"
// #2135: an anonymous union member can hold a variant with a nontrivial constructor and destructor
// ([class.union.anon]). The class's own constructor and destructor neither construct nor destroy
// it ([class.base.init]/9, [class.dtor]/13): placement new and an explicit destructor call do.
// EXIT: 0
#include <new>

int constructed;
int destroyed;

struct Tracked {
  int value;
  Tracked(int v) : value(v) { ++constructed; }
  ~Tracked() { ++destroyed; }
};

struct Slot {
  int tag;
  union {
    Tracked held;
  };
  Slot() : tag(0) {}
  Slot(int v) : tag(1), held(v) {}
  ~Slot() {}
};

template <class V> struct Node {
  Node* next = nullptr;
  union {
    V value;
  };
  Node() {}
  ~Node() {}
};

template <class V> struct Box {
  union {
    V value;
  };
  Box(int v) : value(v) {}
  ~Box() { value.~V(); }
};

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  {
    Slot empty;
    checks.fail_if("constructed-0", (constructed != 0 || empty.tag != 0) ? true : false);
    new (&empty.held) Tracked(7);
    checks.fail_if("constructed-1", (constructed != 1 || empty.held.value != 7) ? true : false);
    empty.held.~Tracked();
    checks.fail_if("destroyed-1", (destroyed != 1) ? true : false);
  }
  checks.fail_if("destroyed-1-2", (destroyed != 1) ? true : false);
  {
    Slot full(9);
    checks.fail_if("constructed-2", (constructed != 2 || full.held.value != 9) ? true : false);
  }
  checks.fail_if("destroyed-1-3", (destroyed != 1) ? true : false);
  {
    Node<Tracked> node;
    checks.fail_if("constructed-2-2", (constructed != 2 || node.next) ? true : false);
    new (&node.value) Tracked(11);
    node.value.value += 1;
    checks.fail_if("node-value-value", (node.value.value != 12) ? true : false);
    node.value.~Tracked();
  }
  checks.fail_if("constructed-3", (constructed != 3 || destroyed != 2) ? true : false);
  {
    Box<Tracked> box(8);
    checks.fail_if("constructed-4", (constructed != 4 || box.value.value != 8) ? true : false);
  }
  const int final_status = destroyed == 3 ? 0 : 11;
  checks.check("destroyed-3", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
