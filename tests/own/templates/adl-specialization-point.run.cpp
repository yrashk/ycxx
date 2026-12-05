// [temp.point], [basic.lookup.argdep]: a call in a template whose argument is a class template
// specialization named only through the template's arguments, `box<Late>` for `get<0>(t)`,
// instantiates that specialization at the point of instantiation, where `Late` is complete; not
// where the template defines the call, before `Late` is declared. std::tuple's `==` reads its
// elements this way.
// EXIT: 0
namespace s {
template <class T>
struct box {
  T value;
};
template <int I, class T>
const T& get(const box<T>& b) {
  return b.value;
}
}  // namespace s

namespace n {
template <int I>
void get();
template <class T>
constexpr bool readable() {
  return requires(const T& t) { get<0>(t); };
}
template <class T>
constexpr bool comparable() {
  return requires(const T& t) { get<0>(t) == get<0>(t); };
}
template <class T>
int read(const T& t) {
  return get<0>(t).v;
}
}  // namespace n

struct Late {
  int v;
  friend bool operator==(const Late& a, const Late& b) { return a.v == b.v; }
};
struct Other {
  int v;
};

static_assert(n::readable<s::box<Late>>());
static_assert(n::comparable<s::box<Late>>());
static_assert(!n::comparable<s::box<Other>>());

int main() {
  s::box<Other> o{{5}};
  return n::read(o) == 5 ? 0 : 1;
}
