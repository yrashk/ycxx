#include "shapes.hpp"

int main() {
  if (dot(make_p(1), make_p(2)) != 10.0) return 1;
  if (sum_f2(make_f2(3)) != 34.0f) return 2;
  if (sum_f3(make_f3(1)) != 123.0f) return 3;
  if (get_f1(make_f1(1.5f), 4) != 6.0f) return 4;
  DL dl = make_dl(2.5, 7);
  if (dl.d != 2.5 || dl.l != 7 || sum_dl(dl) != 32.0) return 5;
  LD ld = make_ld(3, 0.25);
  if (ld.l != 3 || ld.d != 0.25 || sum_ld(ld) != 30.25) return 6;
  IF i = make_if(4, 0.5f);
  if (i.i != 4 || i.f != 0.5f || sum_if(i) != 40.5f) return 7;
  FID fid = make_fid(1.5f, 2, 0.125);
  if (fid.f != 1.5f || fid.i != 2 || fid.d != 0.125 || sum_fid(fid) != 170.125) return 8;
  Arr arr = make_arr(3);
  if (arr.v[0] != 3 || arr.v[1] != 1.5) return 9;
  if (sum_nested(make_nested(2), arr) != 1831.5) return 10;
  Derived d = make_derived(1.5, 3);
  if (d.b != 1.5 || d.k != 3 || sum_derived(d) != 18.0) return 11;
  A a = make_a(5, 42);
  if (a.kind != 5 || a.u.i != 42 || use_a(a) != 5042) return 12;
  if (use_a(make_a_double(2.5)) != 10) return 13;
  if (get_fd(make_fd(6.25)) != 6.25) return 14;
  if (get_di(make_di(-9)) != -9) return 15;
  if (get_with_empty(make_with_empty(0.75)) != 0.75) return 16;
  if (xmm_spill(1, 2, 3, 4, 5, 6, 7, P{1, 2}, 3) != 32128.0) return 17;
  if (gpr_spill(1, 2, 3, 4, 5, 6, LD{7, 0.5}, 2) != 21221.0) return 18;
  if (mixed_fill(1, 2, 3, 4, 5, DL{0.5, 6}, LD{7, 0.25}, 8) != 8101065.0) return 19;
  Holder h{3};
  P s = h.scaled(P{1, 2});
  if (s.x != 3 || s.y != 6) return 20;
  P m = p_maker()(1.5);
  if (m.x != 3 || m.y != 6) return 21;

  Big big = make_big(4);
  if (big.a != 4 || big.b != 5 || big.c != 6 || sum_big(big) != 456) return 22;
  BigF bf = make_bigf(0.5);
  if (bf.a != 0.5 || bf.b != 1 || bf.c != 1.5 || sum_bigf(1, bf, 2) != 21606.0) return 23;
  if (sum_wide(9, Wide{1, 2, 3}, 4) != 43219) return 24;
  Tagged t = make_tagged(3, 11);
  if (t.kind != 3 || t.u.i != 11 || use_tagged(t, 2) != 203011) return 25;
  if (after_memory(Big{1, 2, 3}, 1, 2, 3, 4, 5, 6, 7) != 76543216) return 26;
  // The parameter is a copy: the caller's object is unchanged.
  if (sum_big(big) != 456 || big.a != 4) return 27;
  Pinned pinned = make_pinned("abc", 3);
  if (pinned.v.n != 3 || pinned.v.p[1] != 'b') return 28;
  if (take_pinned(make_pinned("cd", 2), 4) != 422) return 29;
  return 0;
}
