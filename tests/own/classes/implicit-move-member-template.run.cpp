// #2079, #244: the implicit move constructor of W moves its member with the member's constructor
// template, which beats the copy constructor for an xvalue ([class.copy.ctor]/14,
// [over.match.best]). Copies from lvalues select the defaulted copy constructor.
// XFAIL: ycxx the implicit move constructor that calls a member's constructor template is not defined yet; moving W is diagnosed (#244)
// EXIT: 0
int calls;
struct C { int v; C(int x) : v(x) {} C(const C&) = default; template <class T> C(T&& o) : v(o.v + 100) { ++calls; } };
struct W { C c; };
W pass(W w) { return w; }
int main() {
  W a{C(1)};
  W b(static_cast<W&&>(a));
  if (b.c.v != 101 || calls != 1) return 1;
  W c(a);
  if (c.c.v != 1 || calls != 1) return 2;
  if (pass(c).c.v != 101 || calls != 2) return 3;
  return 0;
}
