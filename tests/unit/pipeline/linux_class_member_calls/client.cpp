#include "shapes.hpp"

int main() {
  // A prvalue argument initializes the parameter; an lvalue is copied into a temporary first.
  Copied c = make_copied("abc", 3);
  if (c.v.n != 3 || c.copies != 0 || c.v.p[2] != 'c') return 1;
  if (take_copied(make_copied("abc", 3), 4) != 430) return 2;
  if (take_copied(c, 4) != 431 || c.copies != 0) return 3;
  Unmovable u = make_unmovable("abc", 3);
  if (u.v.n != 3 || u.v.p[1] != 'b') return 4;
  if (take_unmovable(make_unmovable("cd", 2), 4) != 422) return 5;
  HoldsCopied h = make_holds_copied("x", 5);
  if (h.c.copies != 0 || h.k != 5) return 6;
  if (take_holds_copied(h, 1) != 1215 || take_holds_copied(make_holds_copied("x", 5), 1) != 1205) return 7;
  CopiedArray a = make_copied_array("ab");
  if (a.c[1].v.n != 2 || a.c[0].copies != 0) return 8;
  if (take_copied_array(a) != 1212 || a.c[1].copies != 0) return 9;
  FromCopied f = make_from_copied("z", 9);
  if (f.k != 9 || take_from_copied(f) != 319) return 10;
  int destroyed = 0;
  {
    HoldsCounted counted = make_holds_counted(&destroyed, 7);
    if (destroyed != 0) return 11;
    // The caller destroys the parameter's temporary after the call's full-expression, once.
    const long seen = take_holds_counted(counted);
    if (seen != 7 || destroyed != 1) return 12;
  }
  if (destroyed != 2) return 13;
  HoldsMoveOnly m = make_holds_move_only("m");
  if (m.m.moves != 0 || take_holds_move_only(make_holds_move_only("m")) != 40) return 14;
  if (take_holds_move_only(static_cast<HoldsMoveOnly&&>(m)) != 41) return 15;
  DefaultedCopied d = make_defaulted_copied("d");
  if (d.c.copies != 0 || take_defaulted_copied(d) != 51) return 16;
  if (take_holds_sealed(make_holds_sealed("xy"), 1) != 184) return 17;
  Box<View> b = make_box("b", 2);
  if (b.t.n != 2 || take_box(b) != 102 || take_box(make_box("b", 2)) != 2) return 18;

  Wrapped w = make_wrapped("c", 3);
  if (w.v.n != 3 || take_wrapped(w, 2) != 232) return 19;
  WrappedLong wl = make_wrapped_long("b", 8);
  if (wl.k != 8 || take_wrapped_long(wl, 3) != 1783) return 20;
  HoldsDefaulted hd = make_holds_defaulted("e", 4);
  if (hd.d.v.n != 4 || take_holds_defaulted(hd, 5) != 540) return 21;
  Pair<View> p = make_pair("pq");
  if (p.b.n != 2 || take_pair(p, 6) != 1366) return 22;
  Tagged t = make_tagged("t", 3);
  if (t.kind != 2 || t.u.v.n != 3 || take_tagged(t, 4) != 2034) return 23;
  return 0;
}
