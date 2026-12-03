// A qualified definition binds its name in its target scope, not where it appears
// ([dcl.meaning.general]): `O::less` declares nothing in `n`, so `less<>` names the class
// template (#1817).
namespace n {
struct O {
  static const O less;
  static int count;
  int v;
};
inline constexpr O O::less{1};
int O::count = 2;
template <class T = void> struct less {
  bool operator()(int a, int b) const { return a < b; }
};
int count() { return 3; }
template <class T> int f(T t) { return less<>{}(t, 2) ? 0 : 1; }
int g() { return less<int>{}(1, 2) && count() == 3 ? 0 : 1; }
namespace inner {
struct P { static int w; };
}  // namespace inner
int inner::P::w = 4;
int w() { return 5; }
}  // namespace n
struct Q { static int z; };
int Q::z = 6;
template <class T> struct z { int v = 7; };
int main() {
  if (n::f(1) != 0 || n::g() != 0) return 1;
  if (n::O::less.v != 1 || n::O::count != 2) return 2;
  if (n::inner::P::w != 4 || n::w() != 5) return 3;
  if (Q::z != 6 || z<int>{}.v != 7) return 4;
  return 0;
}
