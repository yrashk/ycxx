// [over.match.conv]/1.1: an explicit conversion function is a candidate only when it yields the
// target type up to a qualification conversion; int to bool is a boolean conversion.
struct Count {
  int v;
  explicit operator int() const { return v; }
};

bool test(Count c) {
  if (c) return true; //! error
  return !c; //! error
}
