// [dcl.init.aggr], [basic.life]/1, [expr.const]: the elements of a local record array are
// initialized in order, and an element's lifetime begins when its initialization completes. A
// later element's initializer can read an earlier element or call a member function on it
// (#2066).
struct Text { const char* data; int size; };
constexpr int earlier() {
  Text t[2] = {{"ab", 2}, {t[0].data, t[0].size + 1}};
  return t[1].size * 100 + t[1].data[1];
}
static_assert(earlier() == 300 + 'b');

// A flat record array orders each field's initialization.
struct C {
  int v;
  constexpr int twice() const { return v * 2; }
};
constexpr int during() {
  C cs[3] = {{1}, {cs[0].twice()}, {cs[1].twice() + cs[0].v}};
  return cs[2].v;
}
static_assert(during() == 5);

// Elements with constructors, class members and bases.
struct P { int v; constexpr P(int x) : v(x) {} constexpr int next() const { return v + 1; } };
constexpr int constructed() {
  P ps[3] = {P(1), P(ps[0].next()), P(ps[1].v * 10)};
  return ps[2].v;
}
static_assert(constructed() == 20);
struct Node { Text name; int kids[2]; };
struct Named : Node { int id; };
constexpr int nested() {
  Named ns[2] = {{{{"x", 1}, {2, 3}}, 4}, {{ns[0].name, {ns[0].kids[1], 0}}, ns[0].id + 1}};
  return ns[1].kids[0] * 10 + ns[1].id + ns[1].name.size;
}
static_assert(nested() == 36);

int main() {}
