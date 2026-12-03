// [over.match.oper]/3, [over.ics.rank]/3.2.3: a member and a non-member operator are ranked as one
// set (#1851). An rvalue binds better to the non-member's `X&&` than to the member's `const&`
// implicit object parameter; an lvalue reaches only the member.
// EXIT: 0
struct X { int operator+(int) const & { return 1; } };
int operator+(X&&, int) { return 2; }
int main() {
  X x;
  if (X{} + 1 != 2) return 1;
  if (x + 1 != 1) return 2;
  return 0;
}
