// Inner fields of an unnamed nested struct belong to the unnamed struct, not the enclosing class.
struct Outer {
  struct {
    short lo, hi;
  } pair;
};

int f(Outer o) {
  return o.lo;  //! error
}
