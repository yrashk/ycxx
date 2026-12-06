// CHECKS: get o sum x-value touch
#include "../coverage-checks.h"
// #2109 [class.friend]/6-7, [temp.inst]/3, [basic.lookup.argdep]/4
// A friend function defined in a member class of a class template is declared by each
// specialization's member class, and argument-dependent lookup finds it through that class:
// at any nesting depth, with the outer parameters, constrained, in a member class defined
// outside its template, in a partial specialization's member class and in an explicit
// specialization's. libycxx's iterators and `bitset::reference` declare their operators so.
template <class T> struct O {
  struct N {
    T d;
    friend T get(const N& x) { return x.d + T(1); }
    friend constexpr bool operator==(const N& x, const N& y) { return x.d == y.d; }
  };
  T run() const { N n{T(4)}; return get(n); }
};

template <class T> concept equality = requires(T a) { a == a; };
template <class W> struct iota {
  W lo, hi;
  struct iterator {
    W v;
    constexpr W operator*() const { return v; }
    constexpr iterator& operator++() { ++v; return *this; }
    friend constexpr bool operator==(const iterator& x, const iterator& y)
      requires equality<W>
    { return x.v == y.v; }
  };
  constexpr iterator begin() const { return {lo}; }
  constexpr iterator end() const { return {hi}; }
};
constexpr int sum(iota<int> r) { int s = 0; for (int x : r) s += x; return s; }
static_assert(sum({1, 5}) == 10);

template <int N> struct B {
  struct outer {
    struct reference {
      int* p;
      friend constexpr void swap(reference x, reference y) noexcept { int t = *x.p; *x.p = *y.p; *y.p = t; }
    };
  };
};

template <class T> struct D { struct N; };
template <class T> struct D<T>::N {
  int d = 5;
  friend int touch(const N& x) { return x.d; }
};

template <class T> struct P;
template <class T> struct P<T*> {
  struct N { int d = 6; friend int touch(const N& x) { return x.d; } };
};
template <> struct P<int> {
  struct N { int d = 7; friend int touch(const N& x) { return x.d; } };
};

// Only one specialization's member class is instantiated, so the friend is defined once.
template <class T> struct Q {
  struct N { friend int once() { return 8; } };
};
Q<int>::N q;
Q<long>::N* unused = nullptr;

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  O<int>::N a{1}, b{1};
  O<long>::N c{2};
  static_assert(sizeof(get(c)) == sizeof(long));
  checks.fail_if("get", (get(a) != 2 || get(c) != 3 || !(a == b) || a != b) ? true : false);
  checks.fail_if("o", (O<int>{}.run() != 5) ? true : false);
  checks.fail_if("sum", (sum({0, 4}) != 6) ? true : false);
  int x = 1, y = 2;
  B<3>::outer::reference rx{&x}, ry{&y};
  swap(rx, ry);
  checks.fail_if("x-value", (x != 2 || y != 1) ? true : false);
  D<int>::N dn;
  P<int*>::N pn;
  P<int>::N en;
  const int final_status = touch(dn) == 5 && touch(pn) == 6 && touch(en) == 7 ? 0 : 5;
  checks.check("touch", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
