// CHECKS: s-bytes b-buf-15 plan
#include "../coverage-checks.h"
// #1191: a class template's member array bound may be any value-dependent constant expression
// ([dcl.array]/1, [temp.dep.constexpr]): a static member constant, `sizeof...`, a conditional and
// arithmetic. Each specialization evaluates it with its arguments bound ([temp.inst]/3), in a
// direct member, a variant member of an anonymous union, a nested class and with a default member
// initializer. The forms are those of libycxx's basic_string, format argument store and tuple_cat.
// EXIT: 0
using size_t = decltype(sizeof(0));

template <class C> struct Buffer {
  static constexpr size_t len = 16 / sizeof(C) > 1 ? 16 / sizeof(C) : 1;
  C* ptr;
  union {
    size_t cap;
    C buf[len];
  };
  constexpr size_t capacity() const { return sizeof(buf) / sizeof(C); }
};
static_assert(sizeof(Buffer<char>) == sizeof(void*) + 16);
static_assert(Buffer<char>{}.capacity() == 16);
static_assert(Buffer<char32_t>{}.capacity() == 4);

template <class... A> struct Store {
  int args[sizeof...(A) == 0 ? 1 : sizeof...(A)];
};
static_assert(sizeof(Store<>) == sizeof(int));
static_assert(sizeof(Store<char, int, long>) == 3 * sizeof(int));

template <int M> struct Arith {
  char next[M + 1];
  char twice[2 * M] = {};
};
static_assert(sizeof(Arith<3>::next) == 4);
static_assert(sizeof(Arith<3>().twice) == 6);

template <size_t N, size_t M> struct Pair {
  int wider[N > M ? N : M];
  int mean[(N + M) / 2];
};
static_assert(sizeof(Pair<2, 5>::wider) == 5 * sizeof(int));
static_assert(sizeof(Pair<6, 2>::mean) == 4 * sizeof(int));

// Two bounds of one pattern stay distinct in each specialization.
template <class C> struct Several {
  static constexpr size_t len = 4;
  C a[len];
  C b[len + 1];
  C c[len * 2 - sizeof(C)];
};
static_assert(sizeof(Several<char>::a) == 4 && sizeof(Several<char>::b) == 5 && sizeof(Several<char>::c) == 7);
static_assert(sizeof(Several<short>::c) == 6 * sizeof(short));

template <class C> struct Traits { static constexpr int k = sizeof(C); };
template <class C> struct Qualified { C buf[Traits<C>::k + 1]; };
static_assert(sizeof(Qualified<int>) == 5 * sizeof(int));

template <int M> struct Outer {
  static constexpr int n = M * 2;
  struct Inner { char b[n + 1]; };
};
static_assert(sizeof(Outer<3>::Inner) == 7);

template <class C> struct Initialized {
  static constexpr size_t len = 8 / sizeof(C);
  C buf[len] = {C(1)};
  int bytes = sizeof(buf);
};

// A local class in a member function's body.
template <class... A> struct Plan {
  static constexpr size_t total = sizeof...(A);
  static int size() {
    struct Entries { int e[total ? total : 1]; } r{};
    return sizeof(r);
  }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Initialized<short> s;
  checks.fail_if("s-bytes", (s.bytes != 8 || s.buf[0] != 1 || s.buf[3] != 0) ? true : false);
  Buffer<char> b{};
  for (size_t i = 0; i < b.capacity(); ++i) b.buf[i] = char('a' + i);
  checks.fail_if("b-buf-15", (b.buf[15] != 'p') ? true : false);
  checks.fail_if("plan", (Plan<>::size() != sizeof(int) || Plan<int, int, int>::size() != 3 * sizeof(int)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
