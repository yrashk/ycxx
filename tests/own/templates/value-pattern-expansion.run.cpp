// #2648: a template argument whose pattern is an expression other than the bare pack
// (`ext<Js * 2 ...>`) is a pack expansion over the packs it names ([temp.variadic]/5,
// [temp.arg.general]): each element is the pattern's value for that element of the packs. In a
// function template's body, a member function's body, a generic lambda's body and a qualified
// name alike. libycxx `ycxx/core/mdspan_sub.hpp` uses it in `submdspan`.
template <int... Vs> struct ext {
  static constexpr int n = (0 + ... + Vs);
  static constexpr int size = sizeof...(Vs);
};
template <int... Js> struct seq {};
template <class... T> constexpr int sizes[] = {int(sizeof(T))...};
constexpr int squares[] = {0, 1, 4, 9, 16};

template <int... Js> constexpr int doubled() {
  ext<Js * 2 ...> e;
  return e.n;
}
template <int... Js> constexpr int forms() {
  int r = ext<(Js * 2)...>::n;  // parenthesized
  r += ext<-Js...>::n;          // unary
  r += ext<Js + Js...>::n;      // the pack twice
  r += ext<squares[Js]...>::n;  // a subscript
  return r;
}
template <int... Js> constexpr int mixed() { return ext<100, Js * 10 ..., 1>::n + ext<1, Js + 1 ..., 2>::size; }
template <class... T, int... J> constexpr int indexed(seq<J...>) { return ext<sizes<T...>[J]...>::n; }
template <int... Js> struct holder {
  static constexpr int f() { return ext<Js * 3 ...>::n; }
  template <class U> static constexpr int g() { return ext<Js * int(sizeof(U))...>::n; }
};
template <int... Js> constexpr int lambdas() {
  auto a = [] { return ext<Js - 1 ...>::size; };
  auto b = []<int... K>(seq<K...>) { return ext<K * 5 ...>::n; };
  return a() * 100 + b(seq<1, 2>{});
}

static_assert(doubled<0, 1>() == 2);
static_assert(doubled<>() == 0);
static_assert(doubled<1, 2, 3>() == 12);
static_assert(forms<1, 2>() == 6 - 3 + 6 + 5);
static_assert(mixed<1, 2>() == 131 + 4);
static_assert(mixed<>() == 101 + 2);
static_assert(indexed<char, int, short>(seq<2, 0>{}) == 3);
static_assert(holder<1, 2>::f() == 9);
static_assert(holder<1, 2>::g<int>() == 12);
static_assert(lambdas<4, 5, 6>() == 315);

int main() {
  int r = doubled<0, 1>() == 2 ? 0 : 1;
  r += holder<2>::g<char>() == 2 ? 0 : 1;
  return r;
}
