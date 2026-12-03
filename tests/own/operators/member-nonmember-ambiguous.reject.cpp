// [over.match.oper]/3, [over.match.best.general]: a member and a non-member operator with equally
// good conversions, ranked as one set, are ambiguous (#1851).
struct A { int operator<<(int) { return 1; } };
int operator<<(A&, int) { return 2; }
int f() {
  A a;
  return a << 1;  //! error: call to 'operator<<' is ambiguous
}
