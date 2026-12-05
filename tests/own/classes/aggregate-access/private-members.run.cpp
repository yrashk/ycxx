// [dcl.init.aggr]/1: a class with a private or protected direct non-static data member, or a
// private or protected direct base, is not an aggregate. Without a user-declared constructor,
// `{}` value-initializes it and `{x}` copies it ([dcl.init.list]/3.5, /3.7) (#2531).
class N {
  int v = 7;
public:
  constexpr int get() const { return v; }
};
class Z {
  int v;
public:
  int get() const { return v; }
};
struct P {
protected:
  int v;
public:
  int get() const { return v; }
};
// Private static data members and member functions leave an aggregate.
struct Pub {
  int a;
private:
  static int s;
  int f() const { return a; }
};
struct Base { int x; };
struct Private : private Base { int get() const { return x; } };
struct Protected : protected Base {};
// A public base that is not an aggregate is an element of one.
struct Holder : N { int y; };
// An anonymous union's members are the class's.
class Hidden {
  union { int i; float f; };
public:
  int get() const { return i; }
};
struct Shown { union { int i; float f; }; };

static_assert(!__is_aggregate(N) && !__is_aggregate(Z) && !__is_aggregate(P));
static_assert(__is_aggregate(Pub) && __is_aggregate(Base) && __is_aggregate(Holder));
static_assert(!__is_aggregate(Private) && !__is_aggregate(Protected));
static_assert(!__is_aggregate(Hidden) && __is_aggregate(Shown));

constexpr N k{};
static_assert(k.get() == 7);
constexpr int copied() {
  N a{};
  N b{a};
  return b.get();
}
static_assert(copied() == 7);

int main() {
  N a{};
  N b;
  N c = N();
  N d{a};
  N e = {b};
  N f{N{}};
  if (a.get() + b.get() + c.get() + d.get() + e.get() + f.get() != 42) return 1;
  Z z{};
  if (z.get() != 0) return 2;
  P p{};
  if (p.get() != 0) return 3;
  Pub u{4};
  if (u.a != 4) return 4;
  Private r{};
  if (r.get() != 0) return 5;
  Holder h{{}, 2};
  Holder g{N{}, 3};
  if (h.get() + h.y + g.get() + g.y != 19) return 6;
  Hidden x{};
  if (x.get() != 0) return 7;
  Shown s{5};
  if (s.i != 5) return 8;
  return 0;
}
