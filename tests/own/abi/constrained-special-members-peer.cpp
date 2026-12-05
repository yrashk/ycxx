// The other side of constrained-special-members.run.cpp, compiled by the peer compiler.
template <class T> constexpr bool assignable = __is_assignable(T&, const T&);
template <class T> constexpr bool const_assignable = __is_assignable(const T&, const T&);
template <class T> concept small = sizeof(T) <= 4;
template <class A, class B> struct Pair {
  A a;
  B b;
  Pair(A x, B y) : a(x), b(y) {}
  Pair(const Pair&) = default;
  Pair(Pair&&) = default;
  Pair& operator=(const Pair& p) requires(assignable<A> && assignable<B>) { a = p.a; b = p.b; return *this; }
  const Pair& operator=(const Pair&) const requires(const_assignable<A> && const_assignable<B>) { return *this; }
};
template <class T> struct Picky {
  T v;
  Picky(T x) : v(x) {}
  Picky(const Picky& o) requires small<T> : v(o.v + 100) {}
  Picky(const Picky&) = default;
};
template <class T> struct Destroy {
  T v;
  Destroy(T x) : v(x) {}
  Destroy(const Destroy&) = default;
  ~Destroy() requires small<T> {}
  ~Destroy() = default;
};
int main_pair(Pair<int, long> p, int k);
long main_picky(Picky<int> p, Picky<long long> q);
int peer_pair(Pair<int, long> p, int k) { return p.a * 10 + int(p.b) + k; }
Pair<int, long> peer_make_pair(int v) { return Pair<int, long>(v, v + 1); }
long peer_picky(Picky<int> p, Picky<long long> q) { return p.v * 1000 + q.v; }
long peer_destroy(Destroy<int> d, Destroy<long long> e) { return d.v * 10 + e.v; }
int peer_calls_back() {
  if (main_pair(Pair<int, long>(1, 2), 3) != 15) return 11;
  Picky<int> p(7);
  Picky<long long> q(8);
  if (main_picky(p, q) != 107 * 1000 + 8) return 12;
  return 0;
}
