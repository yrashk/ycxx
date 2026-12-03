// A deferred nested class (used as a by-value field) still cannot use a default argument declared
// later in its enclosing class ([class.mem.general]/8, [dcl.fct.default]).

struct Outer {
  struct Nested {
    static int f(int x = Outer::later()) { return x; }  //! error
  };
  Nested n;
  static int later(int y = 1) { return y; }
};
