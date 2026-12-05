// #340 item 1: a member class template of a non-template class ([temp.mem]/1), defined in its
// class, named as `O::M<T>` and as `M<T>` in the class, instantiated per argument list.
struct O {
  template <class U>
  struct M {
    U u;
    int get() const { return int(u) + 1; }
    int twice() const;
  };

  template <class U, int N = 2>
  struct Scaled {
    U u;
    int get() const { return int(u) * N; }
  };

  // In the class: a default member initializer, a member's body, a nested class's base.
  M<long> held{4};
  int use() const { return held.get(); }
  int local() const {
    M<short> s{6};
    return s.get();
  }
  struct Derived : M<int> {
    int g() const { return u * 3; }
  };
};
template <class U> int O::M<U>::twice() const { return int(u) * 2; }

// Only the class's members can name a private member template ([class.access]).
class Hidden {
  template <class U> struct M { U u; };

public:
  static int make() {
    M<int> m{9};
    return m.u;
  }
};

template <class T> int deduce(O::M<T> m) { return int(m.u) + 10; }

int main() {
  O::M<int> a{2};
  if (a.get() != 3 || a.twice() != 4) return 1;
  O::M<char> b{'\x05'};
  if (b.get() != 6) return 2;
  O::Scaled<int> c{3};
  if (c.get() != 6) return 3;
  O::Scaled<int, 5> d{3};
  if (d.get() != 15) return 4;
  O o;
  if (o.use() != 5 || o.local() != 7) return 5;
  O::Derived e{{2}};
  if (e.g() != 6 || e.get() != 3) return 6;
  if (Hidden::make() != 9 || deduce(O::M<long>{1}) != 11) return 7;
  return 0;
}
