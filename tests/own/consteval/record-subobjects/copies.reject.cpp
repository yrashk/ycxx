// [expr.const], [basic.indet], [expr.add], [class.copy.ctor]: copying a subobject still reads its
// values, under the same rules as reading them one by one (#2033).
struct Pair { int a, b; };
struct Holder { Pair p; int tail; };
constexpr int copy_uninitialized() {
  Holder h;
  h.tail = 1;
  Pair c = h.p;  //! error[gcc]
  return c.a;
}
static_assert(copy_uninitialized() == 0);  //! error

constexpr int past_end() {
  Pair pairs[2] = {{1, 2}, {3, 4}};
  Pair p = pairs[2];  //! error[gcc]
  return p.a;
}
static_assert(past_end() == 0);  //! error

// [class.copy.assign]: assigning to an element past the end.
constexpr int assign_past_end() {
  Pair pairs[2] = {{1, 2}, {3, 4}};
  pairs[2] = pairs[0];  //! error[gcc]
  return pairs[0].a;
}
static_assert(assign_past_end() == 1);  //! error
