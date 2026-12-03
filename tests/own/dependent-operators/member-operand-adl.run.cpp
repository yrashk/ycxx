// [temp.dep.expr]/5: `t.value` is type-dependent when `t`'s type is, so an operator applied to it
// is a dependent call, and its instantiation adds argument-dependent lookup at the point of
// instantiation ([temp.dep.candidate]): it finds the hidden friend of a class declared after the
// template, and a namespace-scope operator declared after it. std::tuple's `==` compares its
// elements this way.
// EXIT: 0
namespace s {
template <class T>
struct box {
  T value;
};
}  // namespace s

namespace n {
template <class T>
bool same(const T& a, const T& b) {
  return a.value == b.value;
}
template <class T>
bool differ(const T* a, const T* b) {
  return !(a->value == b->value);
}
template <class T>
constexpr bool comparable() {
  return requires(const T& t) { t.value == t.value; };
}
}  // namespace n

struct Friend {
  int v;
  friend bool operator==(const Friend& a, const Friend& b) { return a.v == b.v; }
};
struct Free {
  int v;
};
bool operator==(const Free& a, const Free& b) { return a.v == b.v; }
struct None {};

static_assert(n::comparable<s::box<Friend>>());
static_assert(n::comparable<s::box<Free>>());
static_assert(n::comparable<s::box<int>>());
static_assert(!n::comparable<s::box<None>>());

int main() {
  s::box<Friend> f1{{1}}, f2{{1}}, f3{{2}};
  s::box<Free> g1{{3}}, g2{{4}};
  if (!n::same(f1, f2) || n::same(f1, f3)) return 1;
  if (!n::differ(&g1, &g2) || n::differ(&g1, &g1)) return 2;
  return 0;
}
