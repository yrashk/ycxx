// CHECKS: non-template non-template-reversed deduced pointer-template constrained requires-clause dispatch class-member
#include "../coverage-checks.h"
// The "overloaded" idiom with generic lambdas: a generic lambda's function call operator is a
// template ([expr.prim.lambda.closure]/7) when a using-declaration brings it in beside other
// `operator()`s ([namespace.udecl]/1), so the tie-breakers of [over.match.best.general]/2 apply:
// a non-template is better than a template specialization (/2.4), a more specialized template is
// better ([temp.func.order]), and of equally specialized ones the more constrained
// ([temp.func.order]/6, [temp.constr.order]). (#3761)
template <class... Ts> struct OV : Ts... { using Ts::operator()...; };
template <class T> concept Int = __is_same(T, int);
struct Box { int v; };
using Coverage = ycxx_test::Checks<8>;

// A hand-written visit: calls `f` with the alternative `which` selects, as std::visit does.
static int dispatch(int which, const auto& f) {
  Box b{7};
  switch (which) {
    case 0: return f(1);
    case 1: return f(2.5);
    case 2: return f(b);
    default: return f(&b);
  }
}

static int exercise(Coverage& checks) {
  int bad = 0;
  auto l1 = [](int) { return 1; };
  auto l2 = [](auto) { return 2; };
  OV<decltype(l1), decltype(l2)> w{l1, l2};
  if (checks.fail_if("non-template", bool(w(1) != 1 || w(1.5) != 2))) bad |= 1;
  OV<decltype(l2), decltype(l1)> w2{l2, l1};
  // 'c' converts to `int` by a promotion: the specialization's exact match is better (/2.1).
  if (checks.fail_if("non-template-reversed", bool(w2(1) != 1 || w2('c') != 2))) bad |= 2;
  OV o{[](int) { return 1; }, [](auto) { return 2; }};
  if (checks.fail_if("deduced", bool(o(1) != 1 || o(1L) != 2))) bad |= 4;
  OV p{[](auto*) { return 1; }, [](auto) { return 2; }};
  int i = 0;
  if (checks.fail_if("pointer-template", bool(p(&i) != 1 || p(i) != 2))) bad |= 8;
  OV c{[](Int auto) { return 1; }, [](auto) { return 2; }};
  if (checks.fail_if("constrained", bool(c(1) != 1 || c(1.0) != 2))) bad |= 16;
  OV r{[]<class T> requires Int<T> (T) { return 1; }, []<class T>(T) { return 2; }};
  if (checks.fail_if("requires-clause", bool(r(1) != 1 || r(1L) != 2))) bad |= 32;
  OV v{[](int x) { return x; }, [](double) { return 20; }, [](const Box& b) { return b.v * 10; },
       [](auto) { return 99; }};
  if (checks.fail_if("dispatch", bool(dispatch(0, v) != 1 || dispatch(1, v) != 20 || dispatch(2, v) != 70 ||
                                      dispatch(3, v) != 99))) bad |= 64;
  // An ordinary class's non-template member beside a generic lambda's.
  struct M { int operator()(long) const { return 5; } };
  OV m{M{}, [](auto) { return 6; }};
  if (checks.fail_if("class-member", bool(m(1L) != 5 || m(1) != 6))) bad |= 128;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
