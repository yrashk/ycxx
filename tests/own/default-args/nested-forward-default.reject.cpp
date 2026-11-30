// A nested class's default argument cannot rely on a default argument declared later in its
// enclosing class ([class.mem.general]/8, [dcl.fct.default]).

struct Outer {
  struct Nested {
    static int f(int x = Outer::later()) { return x; }  //! error
  };
  static int later(int y = 1) { return y; }
};
