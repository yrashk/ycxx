// The oracle's side of symbols.run.cpp: the declarations alone, so these calls name the test's
// specializations.
long h(const char* s);
template <class A>
auto by_name(A a) -> decltype(h(a));

namespace n {
struct E { int v; };
inline long mk(E e);  // declared for the return type; not used here
}  // namespace n
template <class T>
auto by_adl(T e) -> decltype(mk(e));

struct S {
  short x;
  short m() const;
};
template <class T>
auto field(const T& t) -> decltype(t.x);
template <class T>
auto method(const T& t) -> decltype(t.m());
template <class T>
auto deref(T p) -> decltype(*p);

long peer() {
  S s{4};
  int i = 6;
  return by_name("ab") + by_adl(n::E{5}) + field(s) + method(s) + deref(&i);
}
