// #3104: a static operator() called through an object is a comma of the object and the call.
// Returning its class prvalue initializes the result object directly ([expr.call]/2,
// [over.call.object], [class.copy.elision]/1). libycxx's pair operator<=> has this shape: it
// returns `__synth_three_way(x, y)` through an inline constexpr function object.
// EXIT: 0
struct Ordering {
  int value;
};

struct Pinned {
  int value;
  explicit Pinned(int n) : value(n) {}
  Pinned(const Pinned&) = delete;
};

struct Synth {
  static Ordering operator()(int a, int b) { return Ordering{(a > b) - (a < b)}; }
};
inline constexpr Synth synth{};

struct Make {
  static Pinned operator()(int n) { return Pinned(n); }
};
inline constexpr Make make{};

Ordering compare(int a1, int a2, int b1, int b2) {
  if (auto c = synth(a1, b1); c.value != 0) return c;
  return synth(a2, b2);
}

Pinned pinned(int n) { return make(n); }

int main() {
  if (compare(1, 5, 2, 0).value != -1) return 1;
  if (compare(1, 5, 1, 0).value != 1) return 2;
  if (compare(1, 5, 1, 5).value != 0) return 3;
  const Pinned p = pinned(42);
  return p.value == 42 ? 0 : 4;
}
