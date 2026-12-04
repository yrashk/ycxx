// [special]/6, [class.copy.assign]/9, [temp.constr.atomic], [temp.inst]/3, #2156: a constrained
// special member whose requires-clause names a static data member of its own class template,
// as libycxx's std::tuple does (`requires __trivial_copy_assign`, core/tuple.hpp). Eligibility
// reads the specialization's member, initialized from a fold over the class's pack.
template <class T> constexpr bool trivially_copyable = __is_trivially_copyable(T);

template <class... Ts>
struct Tuple {
  static constexpr bool trivial = (trivially_copyable<Ts> && ...);
  int marks = 0;
  Tuple() = default;
  Tuple(const Tuple&) = default;
  Tuple& operator=(const Tuple&)
    requires trivial
  = default;
  constexpr Tuple& operator=(const Tuple& other)
    requires(!trivial)
  {
    marks = other.marks + 1;
    return *this;
  }
};

template <class T>
struct Sized {
  static constexpr bool wide = sizeof(T) > 1;
  static const bool narrow = sizeof(T) == 1;
  Sized() = default;
  Sized(const Sized&) requires wide = default;
  Sized(const Sized&) requires narrow {}
};

struct Counted {
  Counted& operator=(const Counted&) { return *this; }
};

static_assert(Tuple<int, long>::trivial && !Tuple<Counted>::trivial);

int main() {
  Tuple<int, long> a, b;
  b.marks = 5;
  a = b;
  Tuple<Counted> c, d;
  d.marks = 5;
  c = d;
  Sized<int> e;
  Sized<int> f = e;
  Sized<char> g;
  Sized<char> h = g;
  (void)f;
  (void)h;
  return a.marks == 5 && c.marks == 6 ? 0 : 1;
}
