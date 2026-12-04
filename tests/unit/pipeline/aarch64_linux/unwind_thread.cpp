// Forced unwinding (pthread_exit) through ycxx frames: a constructor's, which has nothing to
// destroy and lets it through, and a partly built aggregate's, whose landing pad destroys the
// completed element (#1932).
void quit(int);
int destroyed;
struct D {
  int id;
  ~D() { destroyed = destroyed * 10 + id; }
};
struct C {
  int v;
  C(int x) : v(x) { quit(x); }
};
int via_ctor(int x) {
  C c(x);
  return c.v;
}
int via_aggregate(int x) {
  struct P {
    D a;
    D b;
  };
  P p{D{1}, D{(quit(x), 2)}};
  return 0;
}
// A frame with a landing pad runs it and resumes the forced unwind.
int via_cleanup(int x) {
  D d{3};
  quit(x);
  return 0;
}
