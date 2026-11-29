// #256: a definition outside the class with a dependent type or initializer. The rest of its
// declarator is in the class's scope, so its initializer names the class's members unqualified
// ([basic.scope.class], [class.static.data]/3); a const integral one initialized by a constant is
// usable in constant expressions ([expr.const]).
// EXIT: 0
template <class T> struct S {
  static constexpr int base = 10;
  static const int v;
  static T t;
  static const int w;
};
template <class T> const int S<T>::v = sizeof(T);
template <class T> T S<T>::t = T(base + 3);
template <class T> const int S<T>::w = base + v;
static_assert(S<int>::v == 4 && S<char>::v == 1);
static_assert(S<short>::w == 12);
int main() {
  S<double>::t += 0.5;
  return S<long>::t == 13 && S<double>::t == 13.5 && S<int>::w == 14 ? 0 : 1;
}
