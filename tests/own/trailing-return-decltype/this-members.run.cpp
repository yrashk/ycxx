// #2181 [expr.prim.this]/3, [expr.prim.id.general]/2, [expr.ref], [dcl.type.decltype]
// A member function's trailing return type names `this` and the class's earlier members, through
// `(*this)` when named without an object, though the class is not complete yet. `this` has the
// declarator's cv-qualifiers.
template <class, class> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
int h(int i) { return i + 1; }

struct B {
  int base = 1;
  mutable int counter = 0;
  int& ref;
  int m(int i) { return i * 2; }
  auto g(int a) -> decltype(h(a) + base) { return h(a) + base; }
  auto t(int a) -> decltype(h(a) + this->base) { return h(a) + base; }
  auto c(int a) -> decltype(m(a)) { return m(a); }
  auto e(int a) -> decltype(this->m(a)) { return m(a); }
  auto k() const -> decltype(this) { return this; }
  auto v() volatile -> decltype(this) { return this; }
  auto cv() const volatile -> decltype(this) { return this; }
  auto lv() const -> decltype((base)) { return base; }
  auto mu() const -> decltype((counter)) { return counter; }
  auto rf() const -> decltype((ref)) { return ref; }
  auto declared() const -> decltype(base) { return base; }
  auto out(int a) const -> decltype(base + a);
  template <class A> auto tg(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto tt(A a) -> decltype(h(a) + this->base) { return h(a) + base; }
  template <class A> auto tc(A a) -> decltype(m(a)) { return m(a); }
  template <class A> auto tk(A) const -> decltype(this) { return this; }
};
auto B::out(int a) const -> decltype(base + a) { return base + a; }
B& object();  // for the types alone
static_assert(same<decltype(object().k()), const B*>);
static_assert(same<decltype(object().v()), volatile B*>);
static_assert(same<decltype(object().cv()), const volatile B*>);
static_assert(same<decltype(object().lv()), const int&>);
static_assert(same<decltype(object().mu()), int&>);
static_assert(same<decltype(object().rf()), int&>);
static_assert(same<decltype(object().declared()), int>);
static_assert(same<decltype(object().tk(1)), const B*>);

template <class K> struct C {
  K base = 1;
  K m(K i) { return i * 2; }
  auto p(int a) -> decltype(h(a) + base) { return h(a) + base; }
  auto j() const -> decltype(this) { return this; }
  auto later(int a) const -> decltype(base + a);
  template <class A> auto g(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto t(A a) -> decltype(h(a) + this->base) { return h(a) + base; }
  template <class A> auto c(A a) -> decltype(m(a)) { return m(a); }
  template <class A> auto k(A) const -> decltype(this) { return this; }
  template <class A> auto u(A a) -> decltype(this->base + a);
};
template <class K> auto C<K>::later(int a) const -> decltype(base + a) { return base + a; }
template <class K> template <class A> auto C<K>::u(A a) -> decltype(this->base + a) { return base + a; }
static_assert(same<decltype(C<long>{}.j()), const C<long>*>);
static_assert(same<decltype(C<long>{}.k(1)), const C<long>*>);
static_assert(same<decltype(C<long>{}.g(1)), long>);
static_assert(same<decltype(C<long>{}.later(1)), long>);

int main() {
  int r = 7;
  B b{1, 0, r};
  if (b.g(1) != 3 || b.t(1) != 3 || b.c(2) != 4 || b.e(3) != 6 || b.out(2) != 3) return 1;
  if (b.k() != &b || &b.lv() != &b.base || &b.mu() != &b.counter || &b.rf() != &r) return 2;
  if (b.tg(1) != 3 || b.tt(1) != 3 || b.tc(2) != 4 || b.tk(0) != &b) return 3;
  C<int> c;
  if (c.p(1) != 3 || c.j() != &c || c.later(2) != 3) return 4;
  if (c.g(1) != 3 || c.t(1) != 3 || c.c(2) != 4 || c.k(0) != &c || c.u(3) != 4) return 5;
  return 0;
}
