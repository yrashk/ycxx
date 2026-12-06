// #740 [except.ctor]/2, [class.temporary]/4: an exception from a later operand destroys the
// temporaries that conditionally evaluated operands created, and only those.
// EXIT: 0
// REQUIRES: linux
// PARITY: #72
int events[8];
int count;

struct V {
  int id;
  explicit V(int k) noexcept : id(k) {}
  ~V() noexcept { events[count++] = id; }
  bool ok() const noexcept { return id > 0; }
};

struct E {
  int n;
};

int thrower(bool really) {
  if (really) throw E{7};
  return 1;
}

int main(int argc, char**) {
  const bool t = argc == 1, f = !t;
  try {
    bool r = (t && V(1).ok()) && (f || V(2).ok()) && thrower(t) > 0;
    return r ? 1 : 2;
  } catch (const E& e) {
    if (e.n != 7 || count != 2 || events[0] != 2 || events[1] != 1) return 3;
  }
  count = 0;
  try {
    int v = (f ? V(3).ok() : V(4).ok()) ? thrower(t) : 0;
    return v;
  } catch (const E&) {
    if (count != 1 || events[0] != 4) return 4;
  }
  return 0;
}
