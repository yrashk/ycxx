// [class.copy.assign], [expr.ass], [expr.const]: trivial record assignment into an array element
// or a member, from a braced list, a named record, the element itself or a by-value parameter
// (#1685).
struct Entry { unsigned long long hi, lo; };
struct Table { Entry entries[1]; };
consteval unsigned long long braced() {
  Table value{};
  value.entries[0] = {3, 5};
  return value.entries[0].lo;
}
static_assert(braced() == 5);

consteval unsigned long long named() {
  Entry entries[1]{};
  Entry e{7, 9};
  entries[0] = e;
  entries[0] = entries[0];
  e.lo = 0;
  return entries[0].lo + entries[0].hi;
}
static_assert(named() == 16);

struct Vec2 { double x, y; };
struct Polygon {
  Vec2 points[4];
  int size = 0;
  constexpr void add(Vec2 p) { points[size++] = p; }
};
constexpr int corners() { Polygon q{}; q.add(Vec2{0, 0}); q.add(Vec2{1, 0}); return q.size; }
static_assert(corners() == 2);
constexpr double second_x() { Polygon q{}; q.add(Vec2{0, 0}); q.add(Vec2{1.5, 0}); return q.points[1].x; }
static_assert(second_x() == 1.5);

// A table filled one whole entry at a time, then stored.
struct Big { Entry entries[64]; };
consteval Big fill() {
  Big b{};
  for (unsigned i = 0; i < 64; ++i) b.entries[i] = Entry{i, i * 2ull};
  return b;
}
constexpr Big big = fill();
static_assert(big.entries[63].lo == 126 && big.entries[1].hi == 1);
