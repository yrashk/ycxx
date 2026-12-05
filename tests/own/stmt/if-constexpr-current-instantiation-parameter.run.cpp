// #2564: a constant condition in a class template's member function whose parameters are of the
// current instantiation ([stmt.if]/2, [temp.dep.type]). The condition names none of them, so the
// evaluation imports no object for them; libycxx's expected::__swap_value_with_error has this
// shape (`if constexpr (__cfg::exceptions)` beside `expected& __rhs`).
// EXIT: 0
template <class T> struct Empty {
  int swap_with(Empty& rhs) {
    if constexpr (true) return 1;
    return 0;
  }
};
template <class T> struct Field {
  int v;
  constexpr int size() const { return 3; }
  int f(Field& rhs, Field by_value, const Field& c) {
    auto body = [&] { return rhs.v + by_value.v + c.v; };
    if constexpr (sizeof(T) > 0) return body();
    return 0;
  }
  int g(Field& rhs) {
    if constexpr (Field{}.size() == 3) return rhs.v;
    return 0;
  }
};
int main() {
  Empty<int> e;
  Field<int> a{1};
  if (e.swap_with(e) != 1) return 1;
  if (a.f(a, a, a) != 3) return 2;
  if (a.g(a) != 1) return 3;
  return 0;
}
