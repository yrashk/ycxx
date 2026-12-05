// The oracle's side of member-symbols.run.cpp: the declarations alone, so these calls name the
// test's specializations.
long h(const char* s);
int h(int i);

struct W {
  template <class A> auto g(A a) -> decltype(h(a));
  template <class A> static auto s(A a) -> decltype(h(a));
};

template <class K> struct Box {
  K k;
  template <class A> auto sum(A a) -> decltype(h(a) + K());
  template <class A> auto braced(A a) -> decltype(h(a) + K{});
};

long peer() {
  W w;
  Box<int> b{5};
  return w.g("ab") + W::s(1) + b.sum(1) + b.braced(2);
}
