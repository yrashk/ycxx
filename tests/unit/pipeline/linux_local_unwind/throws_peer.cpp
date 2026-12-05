// The native side of linux_local_unwind's throws (#2162): the thrower of `raise_at`, the catcher
// and the expected logs. They run the same against the peer compiler's own build of the scenarios.
extern "C" void thrown_locals(int*, int);
extern "C" void thrown_class(int*, int);
extern "C" void thrown_operand(int*, int);
extern "C" void thrown_after(int*, int);
extern "C" void thrown_constructor(int*, int);

struct Thrown {
  int code;
};

extern "C" void raise_at(int at) {
  if (at == 4) throw 100 + at;
}

extern "C" int raise_value(int at) {
  raise_at(at);
  return at;
}

namespace {
struct Case {
  void (*scenario)(int*, int);
  int n;
  int log;     // the destructions, in order
  int thrown;  // the `int` caught, 1000 + a `Thrown`'s code, or -1: nothing thrown
};

constexpr Case cases[] = {
  {thrown_locals, 0, 231, -1},       {thrown_locals, 1, 21, 11},       {thrown_locals, 2, 231, 12},
  {thrown_class, 0, 4, -1},          {thrown_class, 3, 4, 1013},       {thrown_operand, 0, 5, 13},
  {thrown_operand, 4, 5, 104},       {thrown_after, 0, 6, -1},         {thrown_after, 4, 6, 104},
  {thrown_after, 5, 6, 15},          {thrown_constructor, 0, 90871, -1}, {thrown_constructor, 6, 9871, 1016},
};
}  // namespace

// 0, or 1 plus the index of the first case whose log or exception differs.
int main() {
  for (int i = 0; i < int(sizeof cases / sizeof cases[0]); ++i) {
    int log = 0, thrown = -1;
    try {
      cases[i].scenario(&log, cases[i].n);
    } catch (int value) {
      thrown = value;
    } catch (const Thrown& t) {
      thrown = 1000 + t.code;
    } catch (...) {
      thrown = -2;
    }
    if (log != cases[i].log || thrown != cases[i].thrown) return 1 + i;
  }
  return 0;
}
