// #1143: `template<> struct n::Q<int>` explicitly specializes class template Q of namespace n from
// the global namespace, which encloses it ([temp.expl.spec]/2, [dcl.meaning.general]/2.3), as a
// program specializes `std::formatter` for its own type.
namespace n {
template <class T> struct Q { int u = 0; int f() const { return 1; } };
namespace inner { template <class T> struct R { static constexpr int v = 0; }; }
inline namespace v1 { template <class T> struct S { static constexpr int v = 0; }; }
}

struct Point { int x, y; };

// A declaration first, then the definition; a global qualifier in a declaration.
template <> struct n::Q<int>;
template <> class ::n::Q<long>;
template <> struct n::Q<int> { int u = 1; };
template <> struct n::Q<long> { int u = 2; int f() const { return 1; } };
template <> struct n::Q<Point> : n::Q<long> {
  int g() const { return f() + 2; }
};
template <> struct n::inner::R<int>;
template <> struct n::inner::R<int> { static constexpr int v = 4; };
template <> struct n::S<int> { static constexpr int v = 5; };
namespace n { template <> struct inner::R<char> { static constexpr int v = 6; }; }

int main() {
  n::Q<int> a;
  n::Q<Point> b;
  n::Q<char> c;
  if (a.u != 1 || b.g() != 3 || b.u != 2 || c.u != 0) return 1;
  static_assert(n::inner::R<int>::v == 4 && n::inner::R<long>::v == 0);
  static_assert(n::S<int>::v == 5 && n::v1::S<int>::v == 5);
  return n::inner::R<char>::v == 6 ? 0 : 2;
}
