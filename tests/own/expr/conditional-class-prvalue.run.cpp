// [expr.cond], [class.temporary], [dcl.init]: materialized conditional class prvalues in
// assignment, function arguments, member access, reference binding, nested conditionals,
// comma expressions, and constant evaluation.
struct Pair {
  int a;
  int b;
};

constexpr Pair make_pair(int x, int y) {
  return Pair{x, y};
}

constexpr int consume(Pair p) {
  return p.a * 10 + p.b;
}

struct Holder {
  Pair p;
  constexpr Holder(bool c, Pair a) : p(c ? a : make_pair(3, 4)) {}
};

constexpr int test_constexpr(bool c1, bool c2) {
  Pair p{9, 9};
  Pair q{5, 6};
  p = c1 ? q : Pair{};
  if (c1 ? (p.a != 5 || p.b != 6) : (p.a != 0 || p.b != 0)) return 1;

  p = c1 ? make_pair(1, 2) : make_pair(3, 4);
  if (c1 ? (p.a != 1 || p.b != 2) : (p.a != 3 || p.b != 4)) return 2;

  int via_arg = consume(c1 ? (c2 ? make_pair(7, 8) : q) : Pair{2, 1});
  int want_arg = c1 ? (c2 ? 78 : 56) : 21;
  if (via_arg != want_arg) return 3;

  int via_member = (c1 ? make_pair(4, 5) : make_pair(6, 7)).b;
  if (via_member != (c1 ? 5 : 7)) return 4;

  const Pair& ref = c1 ? make_pair(8, 9) : Pair{1, 0};
  if (ref.a != (c1 ? 8 : 1) || ref.b != (c1 ? 9 : 0)) return 5;

  int side = 0;
  Pair comma = (side = 1, make_pair(side, 2));
  if (comma.a != 1 || comma.b != 2) return 6;

  Holder h(c1, q);
  if (c1 ? (h.p.a != 5 || h.p.b != 6) : (h.p.a != 3 || h.p.b != 4)) return 7;

  return 0;
}

static_assert(test_constexpr(true, true) == 0);
static_assert(test_constexpr(true, false) == 0);
static_assert(test_constexpr(false, true) == 0);
static_assert(test_constexpr(false, false) == 0);

int g_dtors = 0;
struct TempArg {
  int v;
  ~TempArg() { g_dtors += v; }
};

Pair from_temp(TempArg t) {
  return Pair{t.v, t.v * 2};
}

int main() {
  volatile bool t = true;
  volatile bool f = false;
  if (test_constexpr(t, t) != 0) return 10;
  if (test_constexpr(t, f) != 0) return 11;
  if (test_constexpr(f, t) != 0) return 12;
  if (test_constexpr(f, f) != 0) return 13;

  Pair r{0, 0};
  r = t ? from_temp(TempArg{3}) : from_temp(TempArg{7});
  if (r.a != 3 || r.b != 6 || g_dtors != 3) return 14;
  r = f ? from_temp(TempArg{3}) : from_temp(TempArg{7});
  if (r.a != 7 || r.b != 14 || g_dtors != 10) return 15;
  return 0;
}
