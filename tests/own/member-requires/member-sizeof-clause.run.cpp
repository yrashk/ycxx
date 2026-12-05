// #1417 review [expr.prim.id.general]/3, [expr.sizeof]: an unevaluated operand of a member's
// requires-clause can name a non-static data member without an object.
// The clause has `this`, so the member is named through `(*this)` (#2181).
template<class T> struct S {
  T member;
  int e() requires (sizeof(member) == 4) { return 1; }
  int e() requires (sizeof(member) != 4) { return 2; }
};
int main() { return S<int>{}.e() == 1 && S<char>{}.e() == 2 ? 0 : 1; }
