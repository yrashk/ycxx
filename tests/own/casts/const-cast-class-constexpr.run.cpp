// #1506, #2396, [expr.const.cast]/3,4, [dcl.type.cv]/4, [expr.const.core]: a class glvalue cast
// changes only cv. It names the same object, gives the requested category, and lets a constant
// evaluation write a mutable member of a const object.
// EXIT: 0
struct Cell {
  int data;
  mutable int memo;
};
constexpr int memoize(const Cell copy) {
  const_cast<Cell&>(copy).memo = 9;
  return copy.data + copy.memo;
}
static_assert(memoize(Cell{5, 0}) == 14);
constexpr int through(const Cell& c) {
  Cell& m = const_cast<Cell&>(c);
  return &m == &c ? 1 : 0;
}
constexpr Cell global{1, 2};
static_assert(through(global) == 1);
static_assert(__is_same(decltype(const_cast<Cell&>(global)), Cell&));
static_assert(__is_same(decltype(const_cast<Cell&&>(global)), Cell&&));
static_assert(__is_same(decltype(const_cast<const volatile Cell&>(global)), const volatile Cell&));
int main() { return memoize(Cell{1, 0}) == 10 ? 0 : 1; }
