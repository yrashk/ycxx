// CHECKS: s w-value read m-sum
#include "../coverage-checks.h"
// #1594, #2395: partial specializations of a static data member template declared in its class, in a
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

// #2395: libycxx's hash_table.hpp shape. The initializers name the class's own parameters and
// members, a partial's argument list names the class's parameter, and one partial reads the
// primary recursively.
template <class T, class U> constexpr bool same = false;
template <class T> constexpr bool same<T, T> = true;
template <class Key, class Value, bool IsMap> struct Table {
  static constexpr bool is_map = IsMap;
  template <class... A> static constexpr bool key_arg = false;
  template <class A> static constexpr bool key_arg<A> = same<A, Value> || (is_map && same<A, Key>);
  template <class A, class B> static constexpr bool key_arg<A, B> = is_map && same<A, Key>;
  template <class A> static constexpr int rank = 0;
  template <class A> static constexpr int rank<A*> = 1 + rank<A>;
  template <class A> static constexpr int rank<const A> = 10 + sizeof(Key);
  template <class A, class B> static constexpr int pair = 0;
  template <class A> static constexpr int pair<Key, A> = 1;
  template <class A> static constexpr int pair<A, A> = 2;
  template <class A> static inline int counter = 5;
  template <class A> static inline int counter<A*> = 7;
  static int sum() { return pair<Key, char> + pair<char, char> + counter<int> + counter<int*>; }
};
using M = Table<int, long, true>;
using U = Table<int, int, false>;
static_assert(!M::key_arg<> && M::key_arg<long> && M::key_arg<int> && !M::key_arg<char>);
static_assert(M::key_arg<int, char> && !M::key_arg<long, char> && !M::key_arg<int, char, char>);
static_assert(U::key_arg<int> && !U::key_arg<int, int>);
static_assert(M::rank<char> == 0 && M::rank<char**> == 2 && M::rank<const char> == 14);
static_assert(M::pair<int, long> == 1 && M::pair<long, long> == 2 && M::pair<char, long> == 0);
template <class T> int read() { return M::key_arg<T> ? 1 : 0; }

// A partial is a static data member template in all else: a deduced type, a lambda in its
// initializer, and a requires-clause.
template <class C> struct D {
  template <class T> static constexpr auto v = T(1);
  template <class T> static constexpr auto v<T*> = 2.5;
  template <class T> static constexpr int f = 0;
  template <class T> static constexpr int f<T&> = [] { return int(sizeof(C)); }();
  template <class T> static constexpr int g = 0;
  template <class T> requires (sizeof(T) > 4) static constexpr int g<T*> = 8;
};
static_assert(D<int>::v<int> == 1 && D<int>::v<int*> == 2.5 && D<int>::v<char> == 1);
static_assert(D<long>::f<int&> == sizeof(long) && D<long>::f<int> == 0);
static_assert(D<int>::g<long*> == 8 && D<int>::g<char*> == 0);

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("s", (S<int>::pick<int>() != 10 || S<int>::pick<char>() != 20 || S<long>::pick<int, int>() != 10) ? true : false);
  int w = S<char>::w<int&>;
  checks.fail_if("w-value", (w != 1 + sizeof(int)) ? true : false);
  checks.fail_if("read", (read<int>() + read<long>() != 2 || read<char>() != 0) ? true : false);
  M::counter<int*> += 1;
  const int final_status = M::sum() == 1 + 2 + 5 + 8 && U::counter<char*> == 7 ? 0 : 4;
  checks.check("m-sum", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
