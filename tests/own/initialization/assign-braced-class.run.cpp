// #3718: `x = {…}` for a class with a trivial copy assignment assigns from a temporary the list
// initializes ([expr.assign]/9, [dcl.init.list]/3.7): by a constructor, for a class that has one,
// and destroyed at the end of the full-expression ([class.temporary]/4). `split_view`'s
// iterator assigns `next = {current, current}` to its `subrange`.
int destroyed = 0;
struct Ctor {
  int a, b;
  Ctor() = default;
  Ctor(int x, int y) : a(x), b(y) {}
};
struct Dtor {
  int a, b;
  Dtor() = default;
  Dtor(int x, int y) : a(x), b(y) {}
  ~Dtor() { ++destroyed; }
};
struct Aggregate {
  int a, b;
  ~Aggregate() { ++destroyed; }
};
template <class I> struct Sub {
  I b{}, e{};
  Sub() = default;
  Sub(I x, I y) : b(x), e(y) {}
};
template <class I> struct It {
  I cur{};
  Sub<I> next;
  void step() { next = {cur, cur + 1}; }
};

int main() {
  Ctor c;
  c = {1, 2};
  if (c.a != 1 || c.b != 2) return 1;
  {
    Dtor d;
    d = {3, 4};
    if (d.a != 3 || d.b != 4 || destroyed != 1) return 2;
    Aggregate g{};
    g = {5, 6};
    if (g.a != 5 || g.b != 6 || destroyed != 2) return 3;
  }
  if (destroyed != 4) return 4;
  It<int> it{7, {}};
  it.step();
  return it.next.b == 7 && it.next.e == 8 ? 0 : 5;
}
