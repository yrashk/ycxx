// #1299 [expr.prim.id.general]/4: a potentially evaluated use of a non-static data member needs
// an object, also in a class's member-specification.
struct A {
  int v;
  static const int n = v;  //! error
  static int s(int x = v) { return x; }  //! error
  int w[v];  //! error
};
int main() {}
