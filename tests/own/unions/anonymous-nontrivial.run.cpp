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

int main() {
  {
    Slot empty;
    if (constructed != 0 || empty.tag != 0) return 1;
    new (&empty.held) Tracked(7);
    if (constructed != 1 || empty.held.value != 7) return 2;
    empty.held.~Tracked();
    if (destroyed != 1) return 3;
  }
  if (destroyed != 1) return 4;
  {
    Slot full(9);
    if (constructed != 2 || full.held.value != 9) return 5;
  }
  if (destroyed != 1) return 6;
  {
    Node<Tracked> node;
    if (constructed != 2 || node.next) return 7;
    new (&node.value) Tracked(11);
    node.value.value += 1;
    if (node.value.value != 12) return 8;
    node.value.~Tracked();
  }
  if (constructed != 3 || destroyed != 2) return 9;
  {
    Box<Tracked> box(8);
    if (constructed != 4 || box.value.value != 8) return 10;
  }
  return destroyed == 3 ? 0 : 11;
}
