// [expr.const], [dcl.init.aggr], [class.base.init], [conv.ptr]: objects with a class member, a
// base class or an array member, built, read and returned in constant evaluation (#1140).
struct Inner { int i; };
struct WithMember { Inner in; };
constexpr bool braced() { WithMember a{{2}}; return a.in.i == 2; }
constexpr bool from_prvalue() { WithMember a{Inner{2}}; return a.in.i == 2; }
constexpr bool bound(const WithMember& d) { return d.in.i == 2; }
static_assert(braced() && from_prvalue() && bound(WithMember{{2}}));

struct Base { int x; };
struct Derived : Base { int y; };
constexpr int aggregate_base() { Derived d{{2}, 3}; d.x += 1; return d.x * 10 + d.y; }
static_assert(aggregate_base() == 33);

struct WithArray { int arr[3]; };
constexpr int array_member() { WithArray a{{1, 2, 3}}; for (int& v : a.arr) v *= 2; return a.arr[2]; }
static_assert(array_member() == 6);

// A base and members initialized by constructors.
struct Point {
  int x, y;
  constexpr Point(int a, int b) : x(a), y(b) {}
};
struct Tagged : Point {
  int tag;
  Inner inner;
  constexpr Tagged(int t) : Point(t, t + 1), tag(t * 2), inner{t * 3} {}
  constexpr int sum() const { return x + y + tag + inner.i; }
};
constexpr int constructed() { Tagged t(1); return t.x + t.y * 10 + t.tag * 100 + t.inner.i * 1000; }
static_assert(constructed() == 3221);
static_assert(Tagged(2).sum() == 15);

// Through a base reference and a base pointer.
constexpr int via_base(const Point& p) { return p.y; }
constexpr int converted() {
  Tagged t(4);
  const Point* p = &t;
  return via_base(t) + p->x;
}
static_assert(converted() == 9);

// Two levels of bases and a member array of records.
struct Pair { int a, b; };
struct Level1 : Base { Pair pairs[2]; };
struct Level2 : Level1 { int z; };
constexpr int nested() {
  Level2 v{{{1}, {{2, 3}, {4, 5}}}, 6};
  v.pairs[1].b += v.x;
  return v.pairs[1].b + v.z;
}
static_assert(nested() == 12);

// Returned into constants, and stored constants.
constexpr Tagged make_tagged() { return Tagged(2); }
constexpr Tagged stored = make_tagged();
static_assert(stored.x == 2 && stored.y == 3 && stored.tag == 4 && stored.inner.i == 6);
constexpr Level2 make_levels() { Level2 v{{{1}, {{2, 3}, {4, 5}}}, 6}; v.pairs[0].a = 7; return v; }
constexpr Level2 levels = make_levels();
static_assert(levels.x == 1 && levels.pairs[0].a == 7 && levels.pairs[1].b == 5 && levels.z == 6);
constexpr Level2 braced_levels{{{1}, {{2, 3}, {4, 5}}}, 6};
static_assert(braced_levels.x == 1 && braced_levels.pairs[1].a == 4 && braced_levels.z == 6);
constexpr int read_stored(const Level2& v) { const Base& b = v; return b.x + v.pairs[1].a; }
static_assert(read_stored(braced_levels) == 5);
