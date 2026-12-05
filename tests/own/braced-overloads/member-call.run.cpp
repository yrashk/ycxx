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

int main() {
  B b;
  if (b.f({3, 4}) + b[{3, 4}] + b({3, 4}) != 14) return 1;
  const B* pb = &b;
  if (pb->f({5, 6}) != 5 || (*pb)[{5, 6}] != 6) return 2;
  Arena arena;
  arena.add({.kind = 2, .a = 3});
  arena.add({.a = 7});
  if (arena.nodes[0].kind != 2 || arena.nodes[0].a != 3 || arena.nodes[1].kind != 0 || arena.nodes[1].a != 7) return 3;
  Picker picker;
  if (picker.pick({1, 2}) != 1) return 4;
  if (picker.pick({7}) != 2) return 5;
  if (picker.keep({1, 2}) != 4) return 6;
  if (picker.put(1, {2, 3}) != 6 || picker.put(1.5, {}) != 1) return 7;
  if (picker.self({6, 7}) != 42) return 8;
  Box<long> box;
  box.set({9, 4});
  if (box.value != 5) return 9;
  return 0;
}
