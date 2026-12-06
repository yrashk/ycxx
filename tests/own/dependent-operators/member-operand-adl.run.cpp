// CHECKS: n-same n-differ n-same-got
#include "../coverage-checks.h"
// [temp.dep.expr]/3, /5: `t.value` and `t.get()` are type-dependent when `t`'s type is, so an
// operator applied to them is a dependent call, and its instantiation adds argument-dependent
// lookup at the point of instantiation ([temp.dep.candidate]). It finds the hidden friend of a
// class declared after the template, and a namespace-scope operator declared after it.
// std::tuple's `==` compares its elements this way, and std::reverse_iterator's `!=` its bases.
// EXIT: 0
namespace s {
template <class T>
struct box {
  T value;
  const T& get() const { return value; }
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
bool same_got(const T& a, const T& b) {
  return a.get() == b.get();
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

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  s::box<Friend> f1{{1}}, f2{{1}}, f3{{2}};
  s::box<Free> g1{{3}}, g2{{4}};
  checks.fail_if("n-same", (!n::same(f1, f2) || n::same(f1, f3)) ? true : false);
  checks.fail_if("n-differ", (!n::differ(&g1, &g2) || n::differ(&g1, &g1)) ? true : false);
  checks.fail_if("n-same-got", (!n::same_got(f1, f2) || n::same_got(g1, g2)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
