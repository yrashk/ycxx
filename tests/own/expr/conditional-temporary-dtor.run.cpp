// [class.temporary]/4: temporaries with non-trivial destructors created inside conditional
// sub-expressions (||, &&, ?:) are destroyed in reverse order of construction at the end of the
// full-expression, and only when the arm that constructs them is actually evaluated.
int order_log = 0;
int ctor_log = 0;
int live_count = 0;

struct Tracked {
  int id;
  Tracked(int i) : id(i) {
    ++live_count;
    ctor_log = ctor_log * 10 + id;
  }
  ~Tracked() {
    --live_count;
    order_log = order_log * 10 + id;
  }
};

bool check_val(const Tracked& t, int want) {
  return t.id == want;
}

bool pair_check(const Tracked& a, const Tracked& b) {
  return a.id + b.id == 3;
}

struct ConstTracked {
  int* out;
  int id;
  constexpr ConstTracked(int* o, int i) : out(o), id(i) {}
  constexpr ~ConstTracked() { *out = *out * 10 + id; }
};

constexpr bool check_const(const ConstTracked& t, int want) {
  return t.id == want;
}

constexpr int test_constexpr() {
  int log = 0;
  bool r1 = true || check_const(ConstTracked{&log, 1}, 1);
  if (!r1 || log != 0) return 1;
  bool r2 = false || check_const(ConstTracked{&log, 2}, 2);
  if (!r2 || log != 2) return 2;
  bool r3 = false && check_const(ConstTracked{&log, 3}, 3);
  if (r3 || log != 2) return 3;
  bool r4 = true && check_const(ConstTracked{&log, 4}, 4);
  if (!r4 || log != 24) return 4;
  bool r5 = true ? check_const(ConstTracked{&log, 5}, 5) : check_const(ConstTracked{&log, 6}, 6);
  if (!r5 || log != 245) return 5;
  bool r6 = false ? check_const(ConstTracked{&log, 7}, 7) : check_const(ConstTracked{&log, 8}, 8);
  if (!r6 || log != 2458) return 6;
  return 0;
}
static_assert(test_constexpr() == 0);

int main() {
  volatile bool vt = true;
  volatile bool vf = false;

  // Short-circuit skipping: no temporary constructed or destroyed.
  if (!(vt || check_val(Tracked(1), 1))) return 1;
  if (order_log != 0 || live_count != 0) return 2;

  if (vf && check_val(Tracked(2), 2)) return 3;
  if (order_log != 0 || live_count != 0) return 4;

  // Taken arms construct and destroy in reverse order at full-expression end.
  if (!(vf || check_val(Tracked(3), 3))) return 5;
  if (order_log != 3 || live_count != 0) return 6;

  if (!(vt && check_val(Tracked(4), 4))) return 7;
  if (order_log != 34 || live_count != 0) return 8;

  // Conditional operator ?:.
  order_log = 0;
  if (!(vt ? check_val(Tracked(5), 5) : check_val(Tracked(6), 6))) return 9;
  if (order_log != 5 || live_count != 0) return 10;
  if (!(vf ? check_val(Tracked(5), 5) : check_val(Tracked(6), 6))) return 11;
  if (order_log != 56 || live_count != 0) return 12;

  // Multiple temporaries in one conditional arm: reverse destruction order of construction.
  ctor_log = 0;
  order_log = 0;
  if (!(vf || pair_check(Tracked(1), Tracked(2)))) return 13;
  if (!((ctor_log == 12 && order_log == 21) || (ctor_log == 21 && order_log == 12)) || live_count != 0) return 14;

  // Nested conditionals across multiple arms in one full-expression.
  order_log = 0;
  bool nested = (vf || check_val(Tracked(1), 1)) && (vf || check_val(Tracked(2), 2));
  if (!nested || order_log != 21 || live_count != 0) return 15;

  return 0;
}
