// CHECKS: a-at read-const a-which ca-which ca-at b-put-1 b-put-2
#include "../coverage-checks.h"
// ζ c2 (#88): member functions of a class template overloaded on the object's const
// qualification: at(i) returns T& on a modifiable object and const T& on a const one, chosen by
// the implicit object parameter; also an overload on the parameter's type T versus char, which
// for Box<char> would declare one signature twice, so only Box<long> is used
// ([temp.class], [over.match.funcs], [class.mfct.non.static], [over.ics.rank]).
// EXIT: 0
template<class T, int N>
struct Arr {
  T data[N];
  T& at(int i) { return data[i]; }
  const T& at(int i) const { return data[i]; }
  int which() { return 1; }
  int which() const { return 2; }
};

template<class T>
struct Box {
  T v;
  int put(T) { return 1; }
  int put(char) { return 2; }
};

int read_const(const Arr<int, 2>& a) { return a.at(1); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Arr<int, 2> a{{1, 2}};
  a.at(0) = 5;
  checks.fail_if("a-at", (a.at(0) != 5) ? true : false);
  checks.fail_if("read-const", (read_const(a) != 2) ? true : false);
  checks.fail_if("a-which", (a.which() != 1) ? true : false);
  const Arr<int, 2>& ca = a;
  checks.fail_if("ca-which", (ca.which() != 2) ? true : false);
  checks.fail_if("ca-at", (&ca.at(1) != &a.data[1]) ? true : false);
  Box<long> b{0L};
  checks.fail_if("b-put-1", (b.put(3L) != 1) ? true : false);
  checks.fail_if("b-put-2", (b.put('c') != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
