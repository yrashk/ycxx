// #2453: `c ? r : sp` with a const and a non-const lvalue of one class is an lvalue of the const
// type ([expr.cond]/4.1, /5); returned by value, it is copied once, as libycxx's
// stringbuf::seekpos does (sstream.hpp:261).
// EXIT: 0
struct Pos {
  long off;
  int copies = 0;
  Pos(long o) : off(o) {}
  Pos(const Pos& o) : off(o.off), copies(o.copies + 1) {}
  bool operator==(const Pos& o) const { return off == o.off; }
};
Pos pick(Pos sp, long v) {
  const Pos r = Pos(v);
  return r == Pos(-1) ? r : sp;
}
struct Trivial { long off; };
Trivial pick2(Trivial sp, long v) {
  const Trivial r{v};
  return r.off == -1 ? r : sp;
}
int main() {
  Pos five(5);
  const Pos a = pick(five, -1), b = pick(five, 3);
  if (a.off != -1 || b.off != 5) return 1;
  Pos m(7);
  const Pos c(8);
  const Pos& ref = true ? c : m;  // binds directly: no copy
  if (&ref != &c) return 2;
  if (pick2({5}, -1).off != -1 || pick2({5}, 3).off != 5) return 3;
  return 0;
}
