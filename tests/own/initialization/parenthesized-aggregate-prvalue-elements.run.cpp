// [expr.type.conv]/2, [dcl.init.general]/16.6.2.2: a parenthesized aggregate prvalue allows narrowing,
// leaves omitted elements value-initialized, copies from a class argument, and takes an empty
// class member.
struct Pair { int first, second; };
struct Single { int value; };
struct E {};
struct Q { [[no_unique_address]] E e; int v; };
int main() {
  Pair narrowed = Pair(1.5, 2);
  Single copy = Single(Single{7});
  Pair partial = Pair(5);
  Q q = Q(E{}, 3);
  return narrowed.first + narrowed.second + copy.value + partial.first + partial.second + q.v == 1 + 2 + 7 + 5 + 3 ? 0 : 1;
}
