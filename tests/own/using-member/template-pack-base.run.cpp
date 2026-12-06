// CHECKS: o l-result
#include "../coverage-checks.h"
// A pack expansion of using-declarators naming each dependent base's operator(), the "overloaded"
// idiom: `template<class... Fs> struct X : Fs... { using Fs::operator()...; };`, with class types
// and with closure types as bases ([namespace.udecl]/1, /3, [temp.variadic], [over.match.call]).
// (#1150, #2587)
// XFAIL: ycxx@linux-x86_64 a class with empty bases returned by value (#641)
// PARITY: #641 ycxx's x86-64 result classification lacks classes with empty bases; arm64 runs it
struct I { int operator()(int) const { return 1; } };
struct C { int operator()(char) const { return 2; } };
struct P { int operator()(const char*) const { return 3; } };
template <class... Fs> struct Overloaded : Fs... {
  using Fs::operator()...;
};
template <class... Fs> Overloaded<Fs...> overload(Fs... fs) { return {fs...}; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Overloaded<I, C, P> o;
  auto l = overload([](int) { return 10; }, [](double) { return 20; });
  int bad = 0;
  if (checks.fail_if("o", bool(o(1) != 1 || o('c') != 2 || o("s") != 3))) bad |= 1;
  if (checks.fail_if("l-result", bool(l(1) != 10 || l(1.5) != 20))) bad |= 2;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
