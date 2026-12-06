// CHECKS: no deep-v i ref r-value
#include "../coverage-checks.h"
// [class.conv.fct]/9: conversion functions are inherited. [conv.general]/4, [over.match.conv]/1.1:
// a contextual conversion to bool considers an explicit operator bool a base declares, called
// on the base class subobject (#1891).
struct B {
  int v;
  explicit operator bool() const { return v != 0; }
};
struct I : B {};
struct J : I {};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks, int argc, char**) {
  I yes{{argc}}, no{{argc - 1}};
  int r = 0;
  if (yes) r += 1;
  checks.fail_if("no", (no) ? true : false);
  if (!no) r += 2;
  r += yes ? 4 : 100;
  if (yes && !no) r += 8;
  J deep{{{2}}};
  while (deep) deep.v -= 1;
  checks.fail_if("deep-v", (deep.v != 0) ? true : false);
  checks.fail_if("i", (I{{0}}) ? true : false);  // a prvalue is materialized before the derived-to-base conversion
  const I& ref = yes;
  checks.fail_if("ref", (!ref) ? true : false);
  const int final_status = r == 15 ? 0 : 10 + r;
  checks.check("r-value", final_status == 0);
  return final_status;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
