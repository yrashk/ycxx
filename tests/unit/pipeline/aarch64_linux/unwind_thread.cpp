// Forced unwinding (pthread_exit) through ycxx frames whose objects the landing pads do not model:
// a constructor's, and a partly built aggregate's. They have no frame description, as on x86-64
// Linux, so the unwind ends there and the thread exits; an exception there would terminate.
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
