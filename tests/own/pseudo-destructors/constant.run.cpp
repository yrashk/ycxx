// #765 [expr.prim.id.dtor], [basic.life], [expr.const]: std::destroy_at and std::destroy in
// constant evaluation. A pseudo-destructor call ends a scalar subobject's lifetime, and the
// enclosing object's trivial destruction does not end it again. Reading it afterwards is
// pseudo.reject.cpp's.
// EXIT: 0
#include <vector>

struct Pair {
  int x;
  int y;
};
struct Trivial {
  int v;
};
struct Holder {
  int values[3];
  double d;
  Trivial t;
  int* p;
};

constexpr int member() {
  Pair p{1, 2};
  std::destroy_at(&p.x);
  return p.y;
}
static_assert(member() == 2);

template <class T> constexpr int pseudo(T v) {
  struct Box {
    T value;
    int kept;
  } box{v, 7};
  box.value.~T();
  return box.kept;
}
static_assert(pseudo(21) == 7);
static_assert(pseudo(1.5) == 7);
static_assert(pseudo("pointer") == 7);

constexpr int elements() {
  int n = 4;
  Holder h{{1, 2, 3}, 0.5, {5}, &n};
  const int sum = h.values[0] + h.values[1] + h.values[2];
  std::destroy(h.values, h.values + 3);
  std::destroy_n(h.values, 0);
  std::destroy_at(&h.d);
  std::destroy_at(&h.t);
  std::destroy_at(&h.p);
  return sum + n;
}
static_assert(elements() == 10);

int main() { return member() + elements() - 12; }
