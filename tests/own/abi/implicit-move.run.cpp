// #244: a class whose implicit move constructor calls its subobjects' moves, by value across
// objects of ycxx and Clang (Itanium C++ ABI §3.1.2.3): it is passed and returned by address.
// PEER: implicit-move-peer.cpp
// EXIT: 0
struct D {
  int v = 0;
  D() {}
  D(D&& o) : v(o.v + 100) {}
  D(const D& o) : v(o.v) {}
};
struct H : D { int k = 7; D d; };

int take(H h);
H give();

int main() {
  H h;
  if (take(static_cast<H&&>(h)) != 207) return 1;  // the argument is moved
  H g = give();
  if (g.v != 100 || g.d.v != 100 || g.k != 9) return 2;
  return 0;
}
