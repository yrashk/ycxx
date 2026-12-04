// #2135: constant evaluation lays out a class whose anonymous union holds a variant with a
// constexpr nontrivial constructor and destructor, and leaves that member unconstructed
// ([class.base.init]/9). Constructing it with std::construct_at is #321.
struct Value {
  int a;
  constexpr Value(int x) : a(x) {}
  constexpr ~Value() {}
};

struct Node {
  int key;
  union {
    Value value;
  };
  constexpr Node() noexcept : key(3) {}
  constexpr Node(int k, int v) noexcept : key(k), value(v) {}
  constexpr ~Node() {}
};

constexpr int empty() {
  Node n;
  return n.key;
}
static_assert(empty() == 3);

constexpr int full() {
  Node n(1, 4);
  int r = n.key + n.value.a;
  n.value.~Value();
  return r;
}
static_assert(full() == 5);
