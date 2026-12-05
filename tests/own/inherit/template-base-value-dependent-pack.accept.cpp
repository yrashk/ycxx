// A pack expansion of value-dependent expressions in a class template's base argument
// ([temp.variadic], [temp.dep.constexpr]) (#308). `int(N + 1)` has a VDep* form since #2392.
template<int... V> struct PS {
  static constexpr int count = sizeof...(V);
  static constexpr int sum = (0 + ... + V);
};
struct S { static constexpr int k = 9; };
template<class... T> struct Q : PS<T::k...> {};
template<int... N> struct R : PS<int(N + 1)...> {};
static_assert(Q<S, S>::count == 2 && Q<S, S>::sum == 18 && R<1, 2, 3>::count == 3 && R<1, 2, 3>::sum == 9);
