// CHECKS: v-a take-1111 x-b-value-4 x-text-2 take-2222 x-b-value-0 r-value a-b-value take-4444
// CHECKS: h-kind n-c-v d-n-v-11 d-n-v-21 e2-how hn-m-v cq-m-v va-v s-v-6 s-v-8
#include "../../coverage-checks.h"
// #157 [dcl.fct.def.default], [class.copy.ctor]/14, [class.copy.assign]/12: defaulted copy and move
// constructors and assignment operators use each subobject's own operation, in order.
// EXIT: 0
int log = 0;
void note(int step) { log = log * 10 + step; }
int take() {
  const int seen = log;
  log = 0;
  return seen;
}

struct Part {
  int value;
  Part(int v) : value(v) {}
  Part(const Part& o) : value(o.value) { note(1); }
  Part(Part&& o) : value(o.value) { o.value = 0; note(2); }
  Part& operator=(const Part& o) { value = o.value; note(3); return *this; }
  Part& operator=(Part&& o) { value = o.value; o.value = 0; note(4); return *this; }
};

struct Trivial {
  int a;
  long b[3];
  Trivial(int v) : a(v) { for (long& e : b) e = v; }
  Trivial(Trivial&&) = default;
  Trivial(const Trivial&) = default;
  Trivial& operator=(Trivial&&) = default;
  Trivial& operator=(const Trivial&) = default;
};

struct Base {
  Part b;
  Base(int v) : b(v) {}
  Base(const Base&) = default;
  Base(Base&&) = default;
  Base& operator=(const Base&) = default;
  Base& operator=(Base&&) = default;
};

struct Whole : Base {
  Part p;
  Part pair[2];
  char text[4];
  int& ref;
  Whole(int v, int& r) : Base(v), p(v + 1), pair{v + 2, v + 3}, text{'a', 'b', 'c', 0}, ref(r) {}
  Whole(const Whole&) = default;
  Whole(Whole&&) = default;
};

struct Assigned : Base {
  Part p;
  Part pair[2];
  short numbers[3];
  Assigned(int v) : Base(v), p(v + 1), pair{v + 2, v + 3}, numbers{1, 2, short(v)} {}
  Assigned& operator=(const Assigned&) = default;
  Assigned& operator=(Assigned&&) = default;
};

// A constructor template never takes the place of the copy of a base class subobject.
struct Greedy {
  int kind;
  Greedy() : kind(0) {}
  Greedy(const Greedy&) : kind(1) {}
  Greedy(Greedy&&) : kind(2) {}
  template <class T> Greedy(T&&) : kind(3) {}
};
struct FromGreedy : Greedy {
  FromGreedy() : Greedy() {}
  FromGreedy(const FromGreedy&) = default;
  FromGreedy(FromGreedy&&) = default;
};

// Only a move: the copy is deleted. A member without a move is copied.
struct OnlyCopy {
  int v;
  OnlyCopy(int x) : v(x) {}
  OnlyCopy(const OnlyCopy& o) : v(o.v + 100) {}
};
struct Mover {
  OnlyCopy c;
  Mover(int v) : c(v) {}
  Mover(Mover&&) = default;
};

// A defaulted move that is deleted is ignored: an rvalue is copied.
struct NoMove {
  int v;
  NoMove(int x) : v(x) {}
  NoMove(const NoMove& o) : v(o.v + 10) {}
  NoMove(NoMove&&) = delete;
  NoMove& operator=(const NoMove& o) { v = o.v + 20; return *this; }
private:
  NoMove& operator=(NoMove&&);
};
struct Copied {
  NoMove n;
  Copied(int v) : n(v) {}
  Copied(const Copied&) = default;
  Copied(Copied&&) = default;
  Copied& operator=(const Copied&) = default;
  Copied& operator=(Copied&&) = default;
};

// A non-const parameter, and one for const beside it.
struct Both {
  int how;
  Both() : how(0) {}
  Both(Both&) = default;
  Both(const Both& o) : how(o.how + 1) {}
};

struct Qualified {
  int v;
  Qualified& operator=(const Qualified&) & = default;
  Qualified& operator=(Qualified&&) & = default;
};

// A const member is copied by an implicit move, whatever its class's move constructor is.
struct CopiedPart {
  int v = 1;
  CopiedPart() {}
  CopiedPart(const CopiedPart& o) : v(o.v + 10) {}
  CopiedPart(CopiedPart&&) = default;
};
struct ConstPart { const CopiedPart m; };
struct MovedPart {
  int v = 1;
  MovedPart() {}
  MovedPart(const MovedPart&) = default;
  MovedPart(MovedPart&& o) : v(o.v + 100) {}
};
struct ConstMovedPart { const MovedPart m; };

// The only copy or move operation is a trivial move.
struct Moved {
  int v;
  Moved(int x) : v(x) {}
  Moved(Moved&&) = default;
};
struct HoldsMoved {
  Moved m;
  HoldsMoved(int x) : m(x) {}
  HoldsMoved(HoldsMoved&&) = default;
};
Moved make_moved(int x) {
  Moved m(x);
  return m;
}

struct VolatileScalar { volatile int v; };
struct HasVolatile {
  VolatileScalar s;
  volatile char text[3];
  HasVolatile& operator=(const HasVolatile&) = default;
};

using Coverage = ycxx_test::Checks<19>;

static int exercise(Coverage& checks) {
  Trivial t(3);
  Trivial u(t);
  Trivial v(static_cast<Trivial&&>(t));
  u = v;
  u.b[2] = 9;
  v = static_cast<Trivial&&>(u);
  checks.fail_if("v-a", (v.a != 3 || v.b[0] != 3 || v.b[2] != 9) ? true : false);

  int target = 7;
  Whole w(4, target);
  Whole x(w);
  checks.fail_if("take-1111", (take() != 1111) ? true : false);
  checks.fail_if("x-b-value-4", (x.b.value != 4 || x.p.value != 5 || x.pair[0].value != 6 || x.pair[1].value != 7) ? true : false);
  checks.fail_if("x-text-2", (x.text[2] != 'c' || &x.ref != &target) ? true : false);
  Whole y(static_cast<Whole&&>(x));
  checks.fail_if("take-2222", (take() != 2222) ? true : false);
  checks.fail_if("x-b-value-0", (x.b.value != 0 || x.pair[1].value != 0 || y.b.value != 4 || y.pair[1].value != 7 || &y.ref != &target) ? true : false);

  Assigned a(10), b(20);
  Assigned& r = (a = b);
  checks.fail_if("r-value", (&r != &a || take() != 3333) ? true : false);
  checks.fail_if("a-b-value", (a.b.value != 20 || a.pair[1].value != 23 || a.numbers[2] != 20 || a.numbers[1] != 2) ? true : false);
  a = static_cast<Assigned&&>(b);
  checks.fail_if("take-4444", (take() != 4444 || b.b.value != 0 || b.pair[0].value != 0 || a.pair[0].value != 22) ? true : false);

  FromGreedy g;
  FromGreedy h(g);
  FromGreedy i(static_cast<FromGreedy&&>(g));
  checks.fail_if("h-kind", (h.kind != 1 || i.kind != 2) ? true : false);

  Mover m(5);
  Mover n(static_cast<Mover&&>(m));
  checks.fail_if("n-c-v", (n.c.v != 105 || m.c.v != 5) ? true : false);

  Copied c(1);
  Copied d(static_cast<Copied&&>(c));
  checks.fail_if("d-n-v-11", (d.n.v != 11) ? true : false);
  d = static_cast<Copied&&>(c);
  checks.fail_if("d-n-v-21", (d.n.v != 21) ? true : false);

  Both e;
  const Both f;
  Both e2(e), f2(f);
  checks.fail_if("e2-how", (e2.how != 0 || f2.how != 1) ? true : false);

  HoldsMoved hm(4);
  HoldsMoved hn(static_cast<HoldsMoved&&>(hm));
  Moved mm = make_moved(7);
  checks.fail_if("hn-m-v", (hn.m.v != 4 || mm.v != 7) ? true : false);

  ConstPart cp;
  ConstPart cq(static_cast<ConstPart&&>(cp));
  ConstMovedPart cr;
  ConstMovedPart cs(static_cast<ConstMovedPart&&>(cr));
  checks.fail_if("cq-m-v", (cq.m.v != 11 || cs.m.v != 1) ? true : false);

  VolatileScalar va{1}, vb{2};
  va = vb;
  HasVolatile ha{{3}, {'a', 'b', 'c'}}, hb{{4}, {'x', 'y', 'z'}};
  ha = hb;
  checks.fail_if("va-v", (va.v != 2 || ha.s.v != 4 || ha.text[2] != 'z') ? true : false);

  Qualified q{6}, s{0};
  s = q;
  checks.fail_if("s-v-6", (s.v != 6) ? true : false);
  q.v = 8;
  s = static_cast<Qualified&&>(q);
  const int final_status = s.v == 8 ? 0 : 16;
  checks.check("s-v-8", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
