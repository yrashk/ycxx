// PEER: explicit-ordinary-peer.cpp
// CHECKS: class-instantiation member-instantiation namespace-instantiation variable-instantiation
// EXIT: 0
#include "../coverage-checks.h"
#include "explicit-ordinary-peer.h"

extern template class Holder<31>;
extern template int Holder<19>::read() const;
extern template int Named::read(int);
template<class T> extern T numbers[2];

int main() {
  ycxx_test::Checks<4> checks;
  checks.check("class-instantiation", Holder<31>{}.read() == 31);
  checks.check("member-instantiation", Holder<19>{}.read() == 19);
  checks.check("namespace-instantiation", Named::read(23) == 34);
  checks.check("variable-instantiation", numbers<int>[0] == 7 && numbers<int>[1] == 13);
  checks.report();
  return checks.passed() ? 0 : 1;
}
