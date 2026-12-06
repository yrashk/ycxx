// CHECKS: times-21 times-negative-8 times-5 times-8 fill-and-sum-15 fill-and-sum-9
// CHECKS: maybe-negate-negative-6 maybe-negate-6 is-q is-q-2 add-k-8 add-k-7-l add-k-b
// CHECKS: scaled-15-l scaled-8
#include "../coverage-checks.h"
// ζ f1 (#88): non-type template parameters of integral types (int, unsigned, long, bool, char),
// alone and after or before a type parameter, given as constant expressions and used inside the
// body as an operand, a condition and an array bound ([temp.param], [temp.arg.nontype],
// [temp.arg.explicit]).
// EXIT: 0
template<int N>
int times(int x) { return x * N; }

template<unsigned N>
int fill_and_sum(int v) {
  int buf[N];
  for (unsigned i = 0; i < N; ++i) buf[i] = v;
  int s = 0;
  for (unsigned i = 0; i < N; ++i) s += buf[i];
  return s;
}

template<bool Negate>
int maybe_negate(int x) {
  if (Negate) return -x;
  return x;
}

template<char C>
bool is(char c) { return c == C; }

template<class T, long K>
T add_k(T x) { return x + K; }

template<int N, class T>
T scaled(T x) { return x * N; }

constexpr int four = 4;

using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  checks.fail_if("times-21", (times<3>(7) != 21) ? true : false);
  checks.fail_if("times-negative-8", (times<-2>(4) != -8) ? true : false);
  checks.fail_if("times-5", (times<2 + 3>(1) != 5) ? true : false);
  checks.fail_if("times-8", (times<four>(2) != 8) ? true : false);
  checks.fail_if("fill-and-sum-15", (fill_and_sum<5>(3) != 15) ? true : false);
  checks.fail_if("fill-and-sum-9", (fill_and_sum<1u>(9) != 9) ? true : false);
  checks.fail_if("maybe-negate-negative-6", (maybe_negate<true>(6) != -6) ? true : false);
  checks.fail_if("maybe-negate-6", (maybe_negate<false>(6) != 6) ? true : false);
  checks.fail_if("is-q", (!is<'q'>('q')) ? true : false);
  checks.fail_if("is-q-2", (is<'q'>('r')) ? true : false);
  checks.fail_if("add-k-8", (add_k<int, 5>(3) != 8) ? true : false);
  checks.fail_if("add-k-7-l", (add_k<long, -3L>(10L) != 7L) ? true : false);
  checks.fail_if("add-k-b", (add_k<char, 1>('a') != 'b') ? true : false);
  checks.fail_if("scaled-15-l", (scaled<3>(5L) != 15L) ? true : false);
  checks.fail_if("scaled-8", (scaled<four * 2>('\1') != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
