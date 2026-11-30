// #1756: a named union nested in a class template, or in a class, has variant members of class
// type with user-declared constructors ([class.union.general]); each union constructor selects
// one of them (format_base.hpp's basic_format_arg<Context>::value).
// EXIT: 0
int constructions;
int destructions;

struct Resource {
  int value;
  explicit Resource(int n) noexcept : value(n) { ++constructions; }
  ~Resource() noexcept { destructions += value; }
};

template <class C> struct Arg {
  struct handle {
    const void* p;
    constexpr explicit handle(const void* q) noexcept : p(q) {}
  };
  union value {
    int i;
    handle h;
    C c;
    constexpr value() noexcept : i() {}
    constexpr value(handle v) noexcept : h(v) {}
    value(int n, int) noexcept : c(n) {}
    ~value() noexcept {}
  };
  value v_;
  Arg() = default;
  explicit Arg(const void* p) noexcept : v_(handle(p)) {}
};

struct Outer {
  union U {
    Resource r;
    explicit U(int n) noexcept : r(n) {}
    ~U() noexcept { r.~Resource(); }
  };
};

template <class T> struct Box {
  union U {
    T t;
    char none;
    U() noexcept : none() {}
    ~U() noexcept {}
  };
  U u;
};

int main() {
  int x = 0;
  Arg<Resource> a;
  Arg<Resource> b(&x);
  if (a.v_.i != 0 || b.v_.h.p != &x) return 1;
  {
    Arg<Resource>::value v(7, 0);
    if (v.c.value != 7) return 2;
    v.c.~Resource();
  }
  { Outer::U u(5); }
  Box<Resource> box;
  (void)box;
  return constructions == 2 && destructions == 12 ? 0 : 3;
}
