// #1716: any member function can have a deleted definition ([dcl.fct.def.delete]): ordinary,
// static, const- or ref-qualified, a member template, a conversion function, an assignment
// operator that is not a copy or move one, and members of a class template. A deleted overload
// still takes part in overload resolution. libycxx `basic_string::operator=(nullptr_t)`
// (`ycxx/core/basic_string.hpp`) is one.
struct A {
  int g(int) { return 1; }
  int g(double) = delete;
  int h(long) const { return 2; }
  int h(int) const = delete;
  A& operator=(decltype(nullptr)) = delete;
  A& operator=(int) { return *this; }
  explicit operator bool() const = delete;
  operator long() const { return 7; }
  static int s(int) { return 3; }
  static int s(char) = delete;
  template <class T> int t(T) { return 4; }
  template <class T> int t(T*) = delete;
  int r() & = delete;
  int r() && { return 6; }
  void why() = delete("C++26 gives a reason");
};
template <class T> struct B {
  int f(T) { return 5; }
  int f(const char*) = delete;
  B& operator=(decltype(nullptr)) = delete;
  B& operator=(T) { return *this; }
  void k() = delete;
  void k() const {}
};
struct D { operator int() const = delete; };
static_assert(!__is_convertible(D, int));
static_assert(__is_convertible(A, long));
template <class X> concept AssignNull = requires(X x) { x = nullptr; };
template <class X> concept CallsG = requires(X x) { x.g(1.0); };
static_assert(!AssignNull<A> && !AssignNull<B<int>> && !CallsG<A>);
int main() {
  A a;
  a = 3;
  B<int> b;
  b = 4;
  const B<int>& cb = b;
  cb.k();
  long l = a;
  return a.g(1) + a.h(2L) + A::s(0) + a.t(0) + b.f(1) + int(l) + A{}.r() == 28 ? 0 : 1;
}
