// CHECKS: virtual-base-construction inherited-argument-evaluation
#include "../coverage-checks.h"

int trace;
int mark(int digit) { trace = trace * 10 + digit; return digit; }
int argument_calls;
int argument() { ++argument_calls; mark(2); return 7; }

struct Virtual { Virtual() { mark(1); } Virtual(int digit) { mark(digit); } };
struct Ordinary { Ordinary() { mark(3); } };
struct WithVirtual : virtual Virtual, Ordinary { using Virtual::Virtual; WithVirtual() = delete; };
struct Middle : WithVirtual { Middle() : WithVirtual(argument()) { mark(4); } };
struct Leaf : Middle {};

#ifndef EXPECT_ARGUMENT_EVALUATION
#if defined(__clang__) && !defined(__ycxx__)
#define EXPECT_ARGUMENT_EVALUATION 1
#else
#define EXPECT_ARGUMENT_EVALUATION 0
#endif
#endif

int main() {
  ycxx_test::Checks<2> checks;
  Leaf leaf;
  checks.check("virtual-base-construction", trace == (EXPECT_ARGUMENT_EVALUATION ? 1234 : 134));
  checks.check("inherited-argument-evaluation", argument_calls == EXPECT_ARGUMENT_EVALUATION);
  checks.report();
  return checks.passed() ? 0 : 1;
}
