// #2575: an alias-id that drops a pack named in its arguments still names that pack
// ([temp.alias]/2, [temp.variadic]/5), so each element of the expansion is checked against the
// alias's parameters: `-1` does not convert to `unsigned` ([temp.arg.nontype]/1).
template <class T, unsigned> using repeat = T;
template <class... A> constexpr int count = sizeof...(A);
template <class T, int... I> constexpr int narrowing = count<repeat<T, I>...>; //! error
constexpr int n = narrowing<int, -1>;
template <class T, int... I> struct S {
  static constexpr int value = count<repeat<T, I>...>; //! error
};
constexpr int m = S<int, 1, -2>::value;
int main() {}
