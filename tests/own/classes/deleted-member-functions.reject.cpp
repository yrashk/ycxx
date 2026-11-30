// #1716: a call that selects a deleted member function is ill-formed ([dcl.fct.def.delete]/2),
// whether overload resolution chose it among others or it is the only one.
struct A {
  int g(int) { return 1; }
  int g(double) = delete;
  void f() = delete;
  A& operator=(decltype(nullptr)) = delete;
  operator int() const = delete;
  static int s(char) = delete;
  template <class T> int t(T*) = delete;
  int u() const = delete;
  int u() { return 0; }
  void w() = delete("C++26 gives a reason");
  int m() { return s('c'); } //! error
};
template <class T> struct B {
  int f(const char*) = delete;
  int f(T) { return 5; }
};
int a1(A& a) { return a.g(1.0); } //! error
void a2(A& a) { a.f(); } //! error
void a3(A& a) { a = nullptr; } //! error
int a4(A& a) { return a; } //! error
int a5() { return A::s('c'); } //! error
int a6(A& a) { int i = 0; return a.t(&i); } //! error
int a7(const A& a) { return a.u(); } //! error
int a8() { B<int> b; return b.f("x"); } //! error
void a9(A& a) { a.w(); } //! error
int main() {}
