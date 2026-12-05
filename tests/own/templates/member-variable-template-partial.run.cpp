// #1594: partial specializations of a static data member template declared in its class, in a
// class and in a class template, chosen by partial ordering and instantiated with the class's
// arguments bound ([temp.spec.partial.general]/1, [temp.spec.partial.member], [temp.mem]).
// EXIT: 0
struct N {
  template <class T> static constexpr int v = 1;
  template <class T> static constexpr int v<T*> = 2;
  template <class T> static constexpr int v<const T*> = 3;
};
static_assert(N::v<long> == 1 && N::v<long*> == 2 && N::v<const long*> == 3);

template <class C> struct S {
  template <class T> static constexpr int w = 1;
  template <class T> static constexpr int w<T&> = sizeof(C) + sizeof(T);
  // As `<unordered_map>`'s hash table selects its emplace path: by the number and kinds of the
  // arguments of a pack.
  template <class... A> static constexpr bool key = false;
  template <class A> static constexpr bool key<A> = sizeof(A) == sizeof(C);
  template <class A, class B> static constexpr bool key<A, B> = true;
  template <class... A> static constexpr int pick() {
    if constexpr (key<A...>)
      return 10;
    else
      return 20;
  }
};
static_assert(S<int>::w<char> == 1 && S<int>::w<char&> == sizeof(int) + 1);
static_assert(S<short>::w<long&> == sizeof(short) + sizeof(long));
static_assert(!S<int>::key<> && S<int>::key<unsigned> && !S<int>::key<char> && S<int>::key<char, char>);

int main() {
  if (S<int>::pick<int>() != 10 || S<int>::pick<char>() != 20 || S<long>::pick<int, int>() != 10) return 1;
  int w = S<char>::w<int&>;
  return w == 1 + sizeof(int) ? 0 : 2;
}
