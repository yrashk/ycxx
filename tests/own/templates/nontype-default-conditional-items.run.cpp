// [temp.param]/16, [expr.cond], [class.mem]
// A conditional default in template heads at namespace scope and of members, each followed by
// what can come next: the item splitter must keep every declaration and the members after (#1779).
template <class T, class U> concept C = sizeof(T) == sizeof(U);
enum class K { a, b };
template <class T, K k = C<T, int> ? K::a : K::b> constexpr K v = k;
static_assert(v<int> == K::a && v<char> == K::b);
template <class T, K k = C<T, int> ? K::a : K::b> using A = int;
A<char> a1 = 0;
struct M {
  template <class T, K k = C<T, int> ? K::a : K::b> static constexpr K f() requires (k == K::a || k == K::b) { return k; }
  template <class T, K k = C<T, int> ? K::a : K::b> static constexpr K g() noexcept { return k; }
  template <class T, K k = C<T, int> ? K::a : K::b> static constexpr auto h() -> K { return k; }
  template <class T, K k = C<T, int> ? K::a : K::b> static constexpr K w = k;
  int after = 7;
  static constexpr int z() { return 3; }
};
static_assert(M::f<int>() == K::a && M::f<char>() == K::b);
static_assert(M::g<char>() == K::b && M::h<int>() == K::a);
static_assert(M::w<char> == K::b);
static_assert(M{}.after == 7 && M::z() == 3);
template <class T, int n = C<T, int> ? 1 : 2> constexpr int r() requires (n > 0) { return n; }
static_assert(r<int>() == 1 && r<char>() == 2);
int main() {}
