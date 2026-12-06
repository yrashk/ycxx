// CHECKS: a-doubled a-doubled-explicit a-widened a-self-peek a-scaled l-doubled l-self-peek
// CHECKS: arr-total
#include "../coverage-checks.h"
// ζ c2 (#88): member functions of a class template call function templates, deducing from a
// member of dependent type, with an explicit argument that is the class's own parameter, and
// with *this, which deduces T from the class template itself (Box<T> declared before the
// function template and defined after it) ([temp.class], [temp.deduct.call],
// [temp.arg.explicit], [temp.dep.candidate]).
// EXIT: 0
template<class T>
struct Box;

template<class T>
T twice(T x) { return x + x; }

template<class R, class T>
R convert(T x) { return x; }

template<class T>
T peek(const Box<T>& b) { return b.v; }

template<int N>
int scale(int x) { return x * N; }

template<class T>
struct Box {
  T v;
  T doubled() const { return twice(v); }
  T doubled_explicit() const { return twice<T>(v); }
  long widened() const { return convert<long>(v); }
  T self_peek() const { return peek(*this); }
  int scaled() const { return scale<3>(v); }
};

template<class T, int N>
struct Arr {
  T data[N];
  int total() const { return scale<N>(1); }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  Box<int> a{5};
  checks.fail_if("a-doubled", (a.doubled() != 10) ? true : false);
  checks.fail_if("a-doubled-explicit", (a.doubled_explicit() != 10) ? true : false);
  checks.fail_if("a-widened", (a.widened() != 5L) ? true : false);
  checks.fail_if("a-self-peek", (a.self_peek() != 5) ? true : false);
  checks.fail_if("a-scaled", (a.scaled() != 15) ? true : false);
  Box<long> l{-2L};
  checks.fail_if("l-doubled", (l.doubled() != -4L) ? true : false);
  checks.fail_if("l-self-peek", (l.self_peek() != -2L) ? true : false);
  Arr<char, 4> arr{};
  checks.fail_if("arr-total", (arr.total() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
