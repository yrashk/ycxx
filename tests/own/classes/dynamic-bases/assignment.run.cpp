// #1780 [class.copy.assign]/9, /12: a polymorphic class's implicit copy and move assignments are
// not trivial. They assign the bases and then the members, and leave the vptrs alone, so an
// assignment through a base reference keeps the object's dynamic type.
// EXIT: 0
int n;
struct Counted {
  int v = 0;
  Counted& operator=(const Counted& o) { v = o.v; ++n; return *this; }
};
struct Shape {
  int id = 1;
  virtual int area() const { return 0; }
  virtual ~Shape() {}
};
struct Square : Shape {
  int side = 2;
  Counted tag;
  int area() const override { return side * side; }
};
struct Named { const char* name = "x"; virtual int len() const { return 1; } };
struct Tile : Square, Named {
  Square parts[2];
  int area() const override { return 100 + side; }
  int len() const override { return 7; }
};
static_assert(!__is_trivially_assignable(Shape&, const Shape&));
static_assert(__is_assignable(Square&, Square&&));
int main() {
  Square a, b;
  b.id = 3;
  b.side = 4;
  b.tag.v = 5;
  a = b;
  if (a.id != 3 || a.side != 4 || a.tag.v != 5 || n != 1 || a.area() != 16) return 1;
  // `Shape`'s assignment through a reference to the `Square`: only `id` changes.
  Shape s;
  s.id = 9;
  Shape& ref = a;
  ref = s;
  if (a.id != 9 || ref.area() != 16) return 2;
  Tile t, u;
  u.side = 6;
  u.name = "tile";
  u.parts[1].side = 8;
  n = 0;
  t = static_cast<Tile&&>(u);
  // `Square`'s `tag`, then each part's.
  if (n != 3 || t.side != 6 || t.parts[1].side != 8 || t.area() != 106) return 3;
  Named& nr = t;
  nr = Named{};
  if (nr.len() != 7 || t.name[0] != 'x') return 4;
  return 0;
}
