// A call whose exception would need a cleanup no landing pad expresses is refused at the call, as
// on x86-64 Linux (#1929): a local of a constructor, whose subobjects the pads do not model.
int thrower(int);
struct Noted {
  int id;
  ~Noted();
};
struct Built {
  int v;
  Built(int x) {
    Noted n{1};
    v = thrower(x);
  }
};
int make(int x) {
  Built b(x);
  return b.v;
}
