// CHECKS: f-result-5 f-result-5-2 f-result-6 g-result u-get h-result l-get k-result pa
#include "../coverage-checks.h"
// ζ c2 (#88): two template-ids name the same specialization when their type arguments are the
// same type and their non-type arguments have the same value after conversion to the
// parameter's type: Arr<2 + 3> is Arr<5>, U<5> is U<5u>, Letter<65> is Letter<'A'>, Box<signed>
// is Box<int>. So a function declared with one spelling and defined with the other is one
// function, and objects of either spelling bind to it ([temp.type], [temp.arg.nontype],
// [over.dcl], [basic.link]).
// EXIT: 0
template<int N>
struct Arr {
  int data[N];
};

template<unsigned N>
struct U {
  int get() const { return N; }
};

template<char C>
struct Letter {
  char get() const { return C; }
};

template<class T>
struct Box {
  T v;
};

int f(Arr<5>&);
int f(Arr<2 + 3>&) { return 5; }
int f(Arr<6>&) { return 6; }

int g(U<5>&);
int g(U<5u>&) { return 1; }

int h(Letter<'A'>&);
int h(Letter<65>&) { return 2; }

int k(Box<int>&);
int k(Box<signed>&) { return 3; }

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Arr<5> a{};
  Arr<10 / 2> b{};
  Arr<6> c{};
  checks.fail_if("f-result-5", (f(a) != 5) ? true : false);
  checks.fail_if("f-result-5-2", (f(b) != 5) ? true : false);
  checks.fail_if("f-result-6", (f(c) != 6) ? true : false);
  U<5> u{};
  checks.fail_if("g-result", (g(u) != 1) ? true : false);
  checks.fail_if("u-get", (u.get() != 5) ? true : false);
  Letter<'A'> l{};
  checks.fail_if("h-result", (h(l) != 2) ? true : false);
  checks.fail_if("l-get", (l.get() != 65) ? true : false);
  Box<int> x{0};
  checks.fail_if("k-result", (k(x) != 3) ? true : false);
  Arr<5>* pa = &b;
  checks.fail_if("pa", (pa != &b) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
