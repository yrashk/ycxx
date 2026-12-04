// #2181 [expr.prim.id.general]/2, Itanium C++ ABI §5.1.6
// A member template's trailing `decltype` that names a member without an object is written as
// `(*this).name`, `dt de fpT 4base`; `this->base` is `pt fpT 4base`. The peer, compiled by the
// oracle, calls these specializations by name.
// PEER: this-symbols-peer.cpp
int h(int i) { return i + 1; }

struct B {
  int base = 1;
  int m(int i) { return i * 2; }
  template <class A> auto g(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto t(A a) -> decltype(h(a) + this->base) { return h(a) + base; }
  template <class A> auto c(A a) -> decltype(this->m(a)) { return m(a); }
};

template <class K> struct C {
  K base = 2;
  template <class A> auto g(A a) -> decltype(h(a) + base) { return h(a) + base; }
  template <class A> auto t(A a) -> decltype(this->base + a) { return base + a; }
};

long peer();

int main() {
  B b;
  C<int> c;
  if (b.g(1) != 3 || b.t(1) != 3 || b.c(2) != 4 || c.g(1) != 4 || c.t(1) != 3) return 1;
  return peer() == 3 + 3 + 4 + 4 + 3 ? 0 : 2;
}
