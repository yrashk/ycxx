// #308: inherited constructors are converting constructors of the derived class
// ([namespace.udecl]/3, [over.match.copy]/1.1), so copy-initialization, a by-value argument and
// a returned value convert through them.
struct A {
  int v;
  A(int x) : v(x) {}
};
struct D : A {
  using A::A;
};

int take(D d) { return d.v; }
D make() { return 6; }

int main() {
  D c = 4;
  return c.v == 4 && take(5) == 5 && make().v == 6 ? 0 : 1;
}
