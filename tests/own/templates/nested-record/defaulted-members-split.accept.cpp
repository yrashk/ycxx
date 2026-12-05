// #1187: `= default;` and `= delete;` special members, at namespace scope, in a class template and
// in member classes of class templates, each followed by every kind of member that can come next
// (AGENTS.md: the item splitter). Nothing after them is lost or run as their body.
struct N {
  N() = default;
  int a = 1;
  N(const N&) = default;
  constexpr int f() const { return a; }
  N& operator=(const N&) = delete;
  using type = int;
  ~N() = default;
  struct Sub { int s = 2; };
  N(N&&) = delete;
  static_assert(sizeof(int) >= 2);
};

template <class T> struct O {
  O() = default;
  T a{};
  O(const O&) = default;
  T f() const { return a; }
  O& operator=(const O&) = default;
  typedef T type;
  ~O() = default;

  struct M {
    M() = default;
    T a{};
    M(const M&) = default;
    T f() const { return a; }
    M& operator=(const M&) = default;
    using type = T;
    M(M&&) = default;
    struct Deep {
      Deep() = default;
      int d = 3;
      Deep(const Deep&) = delete;
      template <class U> U get() const { return U(d); }
      Deep& operator=(Deep&&) = default;
      enum E { e0, e1 };
      ~Deep() = default;
      static int touch(const Deep& x) { return x.d; }
      Deep(Deep&&) = default;
    public:
      static constexpr int k = 4;
      Deep& operator=(const Deep&) = delete;
    };
    M& operator=(M&&) = delete;
    static_assert(sizeof(T) > 0);
    ~M() = default;
  private:
    int hidden = 0;
  public:
    explicit M(int) = delete;
    template <class U> M(U, U) {}
  };
  struct L {
    L() = delete;
    L(const L&) = default;
  };
  int g() const { return 5; }
};

static_assert(N{}.f() == 1);
static_assert(N::Sub{}.s == 2);
static_assert(__is_same(O<long>::M::type, long));
static_assert(O<int>::M::Deep::k == 4);
static_assert(O<int>::M::Deep::e1 == 1);
static_assert(!__is_constructible(O<int>::M::Deep, const O<int>::M::Deep&));
static_assert(!__is_constructible(O<int>::L));
static_assert(!__is_constructible(O<int>::M, int));

int use() {
  O<int> o;
  O<int>::M m;
  O<int>::M::Deep d;
  O<int>::M n(1L, 2L);
  return o.f() + m.f() + n.f() + d.get<int>() + O<int>::M::Deep::touch(d) + o.g();
}
