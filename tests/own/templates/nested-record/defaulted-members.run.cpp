// #1187: special members defaulted or deleted on their first declaration in member classes of class
// templates ([dcl.fct.def.default], [dcl.fct.def.delete]). Each specialization's member class
// decides what they are when it is instantiated ([temp.inst]/3, [temp.dep.type]): trivial,
// nontrivial or deleted ([class.default.ctor], [class.copy.ctor], [class.copy.assign],
// [class.dtor]). `vector`'s `struct __with_alloc { explicit __with_alloc() = default; };`.
// EXIT: 0
int copies, destroyed;
struct Counted {
  int v = 7;
  Counted() = default;
  Counted(const Counted& o) : v(o.v) { ++copies; }
  Counted& operator=(const Counted& o) {
    v = o.v;
    ++copies;
    return *this;
  }
  ~Counted() { ++destroyed; }
};

template <class T> struct Outer {
  struct Tag {
    explicit Tag() = default;
  };
  struct Holder {
    T value;
    Counted c;
    Holder() = default;
    Holder(const Holder&) = default;
    Holder& operator=(const Holder&) = default;
    ~Holder() = default;
  };
  struct Ref {
    T& r;
    Ref() = default;  // deleted: a reference member without an initializer
  };
  struct Inner {
    struct Deep {
      T x = 4;
      Deep() = default;
      Deep(Deep&&) = default;
      Deep& operator=(Deep&&) noexcept = default;
    };
  };
  class Later;
  struct NoCopy {
    NoCopy() = default;
    NoCopy(const NoCopy&) = delete;
    NoCopy& operator=(const NoCopy&) = delete;
    ~NoCopy() = default;
  };
  int k;
  constexpr Outer(Tag) : k(2) {}
};

template <class T> class Outer<T>::Later {
public:
  T k = 5;
  Later() = default;
  Later(const Later&) = default;
  Later& operator=(Later&&) = default;
};

template <class T> struct Outer<T*> {
  struct P {
    T* p;
    P() = default;
    P(const P&) = default;
  };
};

template <> struct Outer<char> {
  struct E {
    int e = 9;
    E() = default;
    E& operator=(const E&) = default;
  };
};

static_assert(!__is_constructible(Outer<int>::Ref));
static_assert(__is_trivially_constructible(Outer<int>::Tag));
static_assert(!__is_constructible(Outer<int>::NoCopy, const Outer<int>::NoCopy&));
static_assert(!__is_assignable(Outer<int>::NoCopy&, const Outer<int>::NoCopy&));
static_assert(__is_nothrow_assignable(Outer<int>::Inner::Deep&, Outer<int>::Inner::Deep&&));
static_assert(!__is_trivially_copyable(Outer<int>::Holder));
static_assert(__is_trivially_copyable(Outer<long*>::P));

int main() {
  Outer<int> o{Outer<int>::Tag{}};
  int r = o.k - 2;
  {
    Outer<int>::Holder h;
    h.value = 3;
    Outer<int>::Holder g = h;
    g.c.v = 1;
    h = g;
    r += h.c.v - 1 + g.value - 3 + (copies == 2 ? 0 : 10);
  }
  r += destroyed == 2 ? 0 : 20;
  Outer<int>::Inner::Deep d;
  Outer<int>::Inner::Deep e = static_cast<Outer<int>::Inner::Deep&&>(d);
  e.x += 1;
  d = static_cast<Outer<int>::Inner::Deep&&>(e);
  r += d.x - 5;
  Outer<int>::Later l, m = l;
  l = static_cast<Outer<int>::Later&&>(m);
  r += l.k - 5;
  long v = 1;
  Outer<long*>::P p;
  p.p = &v;
  Outer<long*>::P q = p;
  r += int(*q.p) - 1;
  Outer<char>::E x, y;
  y.e = 2;
  x = y;
  r += x.e - 2;
  Outer<int>::NoCopy nc;
  (void)nc;
  return r;
}
