// The other side of implicit-move.run.cpp, compiled by Clang: a function that takes a class by
// value and one that returns a moved local, both using the class's implicit move constructor.
struct D {
  int v = 0;
  D() {}
  D(D&& o) : v(o.v + 100) {}
  D(const D& o) : v(o.v) {}
};
struct H : D { int k = 7; D d; };

int take(H h) { return h.v + h.d.v + h.k; }
H give() {
  H h;
  h.k = 9;
  return static_cast<H&&>(h);
}
