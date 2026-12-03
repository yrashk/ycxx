// [class.mem.special], [temp.inst]/3: a special member's requires-clause reads a static constexpr
// data member whose initializer depends on the template arguments. Instantiating the class
// checks the clause to find the eligible special members, and that instantiates the member's
// initializer (#340), as std::tuple's defaulted assignments do.
// EXIT: 0
#include <type_traits>

template <class... T>
struct Assign {
  static constexpr bool trivial = (std::is_trivially_copy_assignable_v<T> && ...);
  Assign& operator=(const Assign&)
    requires trivial
  = default;
  Assign& operator=(const Assign& o)
    requires(!trivial)
  {
    value = o.value + 10;
    return *this;
  }
  int value = 0;
};

struct Heavy {
  Heavy& operator=(const Heavy&) { return *this; }
};

template <class T>
struct Build {
  static constexpr bool ok = sizeof(T) == sizeof(int);
  Build()
    requires ok
  = default;
  Build(int v) : value(v) {}
  ~Build()
    requires ok
  = default;
  ~Build()
    requires(!ok)
  {}
  int value = 7;
};

template <class T>
struct Holder {
  Assign<T> inner;
  static constexpr bool ok = std::is_same_v<T, int>;
};

static_assert(std::is_trivially_copy_assignable_v<Assign<int, char>>);
static_assert(!std::is_trivially_copy_assignable_v<Assign<Heavy>>);
static_assert(std::is_default_constructible_v<Build<int>>);
static_assert(!std::is_default_constructible_v<Build<char>>);
static_assert(std::is_trivially_destructible_v<Build<int>>);
static_assert(!std::is_trivially_destructible_v<Build<char>>);

int main() {
  Assign<int> a, b;
  b.value = 3;
  a = b;
  if (a.value != 3) return 1;
  Assign<Heavy> c, d;
  d.value = 3;
  c = d;
  if (c.value != 13) return 2;
  Build<int> e;
  if (e.value != 7) return 3;
  Holder<int> h;
  h.inner.value = 1;
  Holder<int> g = h;
  if (g.inner.value != 1 || !Holder<int>::ok) return 4;
  return 0;
}
