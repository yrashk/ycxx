// #285. Structured bindings in templates and generic lambdas bind when the initializer's type is
// known, at instantiation ([dcl.struct.bind], [temp.dep]).
#include <utility>
struct S {
  int a;
  long b;
};
template <class C> long walk(const C& c) {
  long t = 0;
  for (auto& [k, v] : c) t += k * v;
  return t;
}
template <class T> auto first_of(T&& t) {
  auto&& [x, y] = static_cast<T&&>(t);
  return x;
}
template <class T> auto& first_ref(T& t) {
  auto& [x, y] = t;
  return x;
}
int main() {
  auto f = [](auto p) {
    auto [x, y] = p;
    return x + y;
  };
  if (f(std::pair<int, int>{1, 2}) != 3 || f(S{3, 4}) != 7) return 1;
  std::pair<int, int> ps[] = {{1, 2}, {3, 4}};
  if (walk(ps) != 14) return 2;
  S ss[] = {{2, 3}};
  if (walk(ss) != 6) return 3;
  int v = 5;
  std::pair<int&, int> pr{v, 1};
  first_ref(pr) = 6;
  if (v != 6) return 4;
  return first_of(std::pair<int, int>{7, 8}) == 7 ? 0 : 5;
}
