// #312: an overload set of explicit and implicit object member functions
// ([over.match.funcs.general]/4–5): their object parameters are compared as any parameters.
// XFAIL: ycxx a set that mixes explicit object member functions with others is not supported yet (#1791)
// EXIT: 0
struct S {
  int f(this S&) { return 1; }
  int f(int) const { return 2; }
  static int f(long, long) { return 3; }
};
int main() { S s; return s.f() == 1 && s.f(0) == 2 && s.f(0L, 0L) == 3 ? 0 : 1; }
