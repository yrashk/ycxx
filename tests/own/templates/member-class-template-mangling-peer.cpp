// The peer of member-class-template-mangling.run.cpp: it defines the same class and declares the
// test's functions, and calls the definitions the test compiled.
struct O {
  template <class U>
  struct M {
    U u;
    int get() const { return int(u) + 1; }
    static int count;
  };
  template <class U, class V>
  struct Pair {
    U u;
    V v;
  };
};
template <class U> int O::M<U>::count = 7;

template <class T>
struct Outer {
  template <class U>
  struct In {
    T t;
    U u;
    int sum() const { return int(t) + int(u); }
  };
};

int take(O::M<int>& m);
int nest(const O::M<O::M<char>>& m);
long pair(O::Pair<int, long> p);
template <class T> int deduce(O::M<T> m);
int both(Outer<long>::In<char>& m);

int peer() {
  O::M<int> m{5};
  if (take(m) != 6 || O::M<int>::count != 7) return 10;
  O::M<O::M<char>> n{{'\x01'}};
  if (nest(n) != 2 || pair({3, 4}) != 7 || deduce(O::M<short>{3}) != 6) return 11;
  Outer<long>::In<char> b{1, '\x02'};
  if (both(b) != 3) return 12;
  return 0;
}
