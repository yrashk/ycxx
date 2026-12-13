// #3718: a nested braced-init-list copy-list-initializes its constructor parameter
// ([dcl.init.list]/3.7, [over.match.list]): no explicit constructor and no narrowing; and `X{{…}}`
// does not copy an X initialized from the inner list ([over.best.ics]/4).
struct X {
  explicit X(int) {}
};
struct P {
  char c;
};
struct TX {
  TX(int, X) {}
};
struct TP {
  TP(int, P) {}
};
struct Triv {
  int a, b;
  Triv(int x, int y) : a(x), b(y) {}
};
TX x{1, {2}}; //! error
TP p{1, {300}}; //! error
Triv u{{6, 7}}; //! error
Triv v{6, 7};
Triv w{v};
Triv z{{v}};
