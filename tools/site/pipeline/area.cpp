// The program ycxx.org's pipeline page follows from source to machine code (tools/site/pipeline-trace).
// CI compiles it on every push to main, runs it, then applies the edit marked below and compiles
// it again, to show what the resident engine re-runs.
struct Circle {
  int r;
};

template <typename T>
constexpr T square(T x) {
  return x * x;
}

static_assert(square(7) == 49);

int area(Circle c) {
  return 3 * square(c.r);  // edit: return square(c.r) * 3;
}

int main() {
  int total = 0;
  for (int r = 1; r <= 3; ++r) total += area(Circle{r});
  return total == 42 ? 0 : 1;  // 3 * (1 + 4 + 9)
}
