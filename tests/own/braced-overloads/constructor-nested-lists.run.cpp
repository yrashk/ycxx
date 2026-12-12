// #3718: in list-initialization by a constructor, a nested braced-init-list is an argument of its own
// ([over.match.list]/1.2, [over.ics.list]) that copy-list-initializes its parameter
// ([dcl.init.list]/3.7): `split_view::end` returns `iterator{*this, ranges::end(base), {}}`.
#include <initializer_list>
struct P { int x, y; };
struct Q { int v; Q(int a, int b) : v(a * 10 + b) {} };
struct E { int v = 7; };
struct T {
  int k;
  T(int a, P p) : k(1 + a + p.x + p.y) {}
  T(int a, Q q, const E& e) : k(2 + a + q.v + e.v) {}
  T(std::initializer_list<int> l, int a) : k(3 + int(l.size()) + a) {}
  T(const char*, const T& other) : k(100 + other.k) {}
};
struct Triv { int a, b; Triv(int x, int y) : a(x), b(y) {} Triv(const Triv&) = default; };
struct Holder { Triv t; Holder(Triv v) : t(v) {} };
template <class U> struct Tm { U u; int k; template <class V> Tm(V v, U w) : u(w), k(int(v)) {} };
// The library's shape: a member class of a class template, its constructor private.
template <class I> struct Sub {
  I b{}, e{};
  Sub() = default;
  Sub(I x, I y) : b(x), e(y) {}
};
template <class I> struct Split {
  class It {
    friend Split;
    I cur;
    Sub<I> next;
    It(Split&, I c, Sub<I> n) : cur(c), next(n) {}
  public:
    int get() const { return int(cur + next.b + next.e); }
  };
  I last = 5;
  It end() { return It{*this, last, {}}; }
  auto end2() { return It{*this, last, {1, 2}}; }
};
int main() {
  T a{1, {2, 3}};            // P aggregate: 1+1+2+3 = 7
  T b{1, {2, 3}, {}};        // Q(2,3)=23, E{} 7: 2+1+23+7 = 33
  T c{{1, 2, 3}, 4};         // 3+3+4 = 10
  Triv t{Triv{4, 5}};
  Tm<Q> m{2.0, {1, 2}};
  T r = {1, {2, 3}};
  if (a.k != 7 || b.k != 33 || c.k != 10 || t.a != 4 || m.k != 2 || m.u.v != 12 || r.k != 7) return 1;
  Split<int> sp;
  if (sp.end().get() != 5 || sp.end2().get() != 8) return 3;
  Holder h{{8, 9}};
  return h.t.a == 8 ? 0 : 2;
}
