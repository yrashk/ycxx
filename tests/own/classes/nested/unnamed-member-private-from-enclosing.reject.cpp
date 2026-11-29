// [class.access.nest]: enclosing class has no special access to private members of a nested unnamed class.
struct Outer {
  class {
    int priv = 1;
  } c;
  int get() { return c.priv; }  //! error
};
