// [temp.friend]/9: a constrained friend a class template defines does not declare the same function
// as a declaration in any other scope. Each specialization defines its own, even when the
// signature does not depend on the template's parameters (#1180 review).
template <class T>
struct A {
  friend constexpr int g(int) requires (sizeof(T) >= 1) { return sizeof(T); }
};
template <class I>
struct Wrap {
  template <class J> friend constexpr int f(J) requires (sizeof(I) >= 1) { return sizeof(I); }
};
int main() {
  A<char> a;
  A<long> b;
  Wrap<int> c;
  Wrap<char> d;
  return 0;
}
