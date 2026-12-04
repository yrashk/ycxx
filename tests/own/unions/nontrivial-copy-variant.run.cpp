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

int main() {
  int live = 0;
  {
    Node a;
    new (&a.value) Text(&live);
    a.engaged = true;
    Node b(a);
    if (live != 2 || b.value.count != &live) return 1;
    Node empty;
    Node copy(empty);
    if (live != 2 || copy.engaged) return 2;
  }
  if (live != 0) return 3;
  {
    Box<Text> a(&live);
    Box<Text> b(a);
    if (live != 2) return 4;
  }
  if (live != 0) return 5;
  Named n(&live);
  n.value.~Text();
  return live;
}
