// CHECKS: providers-score score
#include "../coverage-checks.h"
// [basic.lookup.argdep], [temp.arg.template] (#165)
// EXIT: 0
template<template<class> class T> struct Holder { int value; };

namespace providers {
template<class T> struct Provider {};
int score(const Holder<Provider>& holder) { return holder.value + 1; }
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    Holder<providers::Provider> holder{41};
    checks.fail_if("providers-score", (providers::score(holder) != 42) ? true : false);
    checks.fail_if("score", (score(holder) != 42) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
