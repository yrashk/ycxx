// #2396, [expr.const.cast]/3,4: class and array glvalues, and a class prvalue cast to `T&&`,
// name the same object (the prvalue its materialized temporary). libycxx's function wrappers
// and `any` cast a `const __storage&` this way.
// EXIT: 0
struct S { int v; int w[2]; };
struct storage { int v; };
template <class T> T* target(storage& s) { return reinterpret_cast<T*>(&s.v); }
template <class VT> struct handler {
  static int copy(const storage& s) { return *target<VT>(const_cast<storage&>(s)); }
};
int set(const S& s) { const_cast<S&>(s).v = 5; return s.v; }
int moved(const S& s) { S&& r = const_cast<S&&>(s); return r.w[1]; }
int arr(const int (&a)[2]) { const_cast<int(&)[2]>(a)[0] = 9; return a[0]; }
template <class T> int dep(const T& t) { return const_cast<T&>(t).v; }
volatile S vs{3, {1, 2}};
int vol() { return const_cast<S&>(vs).v; }
constexpr int ce() { S s{1, {2, 3}}; const S& c = s; const_cast<S&>(c).v = 4; return s.v; }
static_assert(ce() == 4);
static_assert(const_cast<S&&>(S{6, {0, 0}}).v == 6);
static_assert(__is_same(decltype(const_cast<S&&>(*(const S*)nullptr)), S&&));
int destroyed = 0;
struct Counted { int v; ~Counted() { ++destroyed; } };
int main() {
  S s{1, {2, 3}};
  storage st{7};
  if (set(s) != 5 || s.v != 5) return 1;
  if (moved(s) != 3) return 2;
  int a[2] = {0, 1};
  if (arr(a) != 9 || a[0] != 9) return 3;
  if (dep(s) != 5 || handler<int>::copy(st) != 7) return 4;
  if (vol() != 3) return 5;
  if (const_cast<S&&>(S{8, {2, 3}}).v != 8 || const_cast<S&&>(static_cast<const S&&>(s)).w[0] != 2) return 6;
  // The materialized temporary is destroyed at the end of the full-expression.
  const int counted = const_cast<Counted&&>(Counted{4}).v;
  if (counted != 4 || destroyed != 1) return 7;
  return 0;
}
