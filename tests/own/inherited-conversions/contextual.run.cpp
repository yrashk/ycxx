// [class.conv.fct]/9: conversion functions are inherited. [conv.general]/4, [over.match.conv]/1.1:
// a contextual conversion to bool considers an explicit operator bool a base declares, called
// on the base class subobject (#1891).
struct B {
  int v;
  explicit operator bool() const { return v != 0; }
};
struct I : B {};
struct J : I {};

int main(int argc, char**) {
  I yes{{argc}}, no{{argc - 1}};
  int r = 0;
  if (yes) r += 1;
  if (no) return 1;
  if (!no) r += 2;
  r += yes ? 4 : 100;
  if (yes && !no) r += 8;
  J deep{{{2}}};
  while (deep) deep.v -= 1;
  if (deep.v != 0) return 2;
  if (I{{0}}) return 3;  // a prvalue is materialized before the derived-to-base conversion
  const I& ref = yes;
  if (!ref) return 4;
  return r == 15 ? 0 : 10 + r;
}
