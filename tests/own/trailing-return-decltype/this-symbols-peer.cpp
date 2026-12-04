// The oracle's side of this-symbols.run.cpp: the declarations alone, so these calls name the
// test's specializations.
int h(int i);

struct B {
  int base = 1;
  int m(int i);
  template <class A> auto g(A a) -> decltype(h(a) + base);
  template <class A> auto t(A a) -> decltype(h(a) + this->base);
  template <class A> auto c(A a) -> decltype(this->m(a));
};

template <class K> struct C {
  K base = 2;
  template <class A> auto g(A a) -> decltype(h(a) + base);
  template <class A> auto t(A a) -> decltype(this->base + a);
};

long peer() {
  B b;
  C<int> c;
  return b.g(1) + b.t(1) + b.c(2) + c.g(1) + c.t(1);
}
