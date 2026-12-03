// [expr.const], [dcl.init.aggr], [class.copy.ctor]: automatic arrays of records with pointer,
// array, class or base subobjects, and copies and member calls on their elements (#1140).
struct Text { const char* data; int size; };
consteval int texts() {
  Text t[] = {{"a", 1}, {"bc", 2}};
  t[0] = t[1];
  return t[0].size + t[1].data[1];
}
static_assert(texts() == 2 + 'c');

struct Node { int kind; int kids[2]; };
constexpr int nodes() {
  Node n[2] = {{1, {2, 3}}, {4, {5, 6}}};
  Node copy = n[1];
  n[1].kids[1] = 7;
  return n[1].kids[1] * 10 + copy.kids[1];
}
static_assert(nodes() == 76);

struct Base { int x; };
struct Derived : Base { Text text; };
constexpr int derived() {
  Derived d[2]{};
  d[1].x = 3;
  d[1].text = Text{"xyz", 3};
  const Base& b = d[1];
  return b.x + d[1].text.size + d[0].x;
}
static_assert(derived() == 6);

// A two-dimensional array, and a temporary array.
constexpr int grid() {
  Text g[2][2] = {{{"a", 1}, {"b", 2}}, {{"c", 3}, {"d", 4}}};
  return g[1][0].size + g[0][1].size;
}
static_assert(grid() == 5);
using Pair = Text[2];
constexpr int temporary() {
  const Pair& p = Pair{{"e", 5}, {"f", 6}};
  return p[1].size;
}
static_assert(temporary() == 6);

// Member calls and copies of elements of a flat record array.
consteval int calls() {
  struct C {
    int v;
    constexpr int twice() const { return v * 2; }
  };
  C cs[2] = {{1}, {2}};
  C c = cs[1];
  cs[0] = c;
  return cs[0].twice() + cs[1].twice();
}
static_assert(calls() == 8);

// An element or object initialized from a conditional prvalue with a value-initialized arm.
struct Entry { int key; int value; };
constexpr int pick(bool b) { Entry e = b ? Entry() : Entry{9, 1}; return e.key; }
static_assert(pick(false) == 9 && pick(true) == 0);
consteval int pick_element(bool b) { const Entry table[] = {b ? Entry() : Entry{9, 1}, {2, 3}}; return table[0].key; }
static_assert(pick_element(false) == 9 && pick_element(true) == 0);
