// CHECKS: size-3 sum size-1 last-20-l last-c bound flag-7 flag-8 count
#include "../coverage-checks.h"
// ζ c2 (#88): function templates deduce a non-type parameter from the argument list of a class
// template specialization (template<int N> int size(const Arr<N>&)), together with a type
// parameter, and of a non-int type (bool, unsigned); the deduced value is usable as a constant
// ([temp.deduct.type], [temp.arg.nontype], [temp.deduct.call]).
// EXIT: 0
template<int N>
struct Arr {
  int data[N];
};

template<class T, int N>
struct Buf {
  T data[N];
};

template<bool B>
struct Flag {};

template<unsigned N>
struct Count {};

template<int N>
int size(const Arr<N>&) { return N; }

template<int N>
int sum(const Arr<N>& a) {
  int s = 0;
  for (int i = 0; i < N; ++i) s += a.data[i];
  return s;
}

template<class T, int N>
T last(Buf<T, N>& b) { return b.data[N - 1]; }

template<int N>
int bound(Arr<N>&) {
  int local[N + 1];
  local[N] = N;
  return local[N];
}

template<bool B>
int flag(Flag<B>&) { return B ? 7 : 8; }

template<unsigned N>
unsigned count(Count<N>*) { return N; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Arr<3> a{{1, 2, 3}};
  checks.fail_if("size-3", (size(a) != 3) ? true : false);
  checks.fail_if("sum", (sum(a) != 6) ? true : false);
  Arr<1> one{{5}};
  checks.fail_if("size-1", (size(one) != 1) ? true : false);
  Buf<long, 2> b{{10L, 20L}};
  checks.fail_if("last-20-l", (last(b) != 20L) ? true : false);
  Buf<char, 3> c{{'a', 'b', 'c'}};
  checks.fail_if("last-c", (last(c) != 'c') ? true : false);
  checks.fail_if("bound", (bound(a) != 3) ? true : false);
  Flag<true> t{};
  Flag<false> f{};
  checks.fail_if("flag-7", (flag(t) != 7) ? true : false);
  checks.fail_if("flag-8", (flag(f) != 8) ? true : false);
  Count<12u> k{};
  checks.fail_if("count", (count(&k) != 12u) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
