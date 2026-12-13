// CHECKS: external-specialization
// PEER: reference-mangling-peer.cpp
#include "../../coverage-checks.h"

struct Callable {
  constexpr int operator()() const { return 42; }
};
inline constexpr Callable callable;
template <const auto& F> int invoke();

int main() {
  ycxx_test::Checks<1> checks;
  checks.check("external-specialization", invoke<callable>() == 42);
  checks.report();
  return checks.passed() ? 0 : 1;
}
