// A constructor's local and initialized subobjects are destroyed by its landing pads when a call
// throws, as any function's locals are (#1932): its frame has an FDE whose LSDA covers its calls.
int thrower(int);
struct Noted {
  int id;
  ~Noted();
};
struct Built {
  Noted first;
  int v;
  Built(int x) : first{1} {
    Noted n{2};
    v = thrower(x);
  }
};
int make(int x) {
  Built b(x);
  return b.v;
}
