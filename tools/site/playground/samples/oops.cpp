// ycxx.org/try: a program with a mistake, to see how ycxx reports it. Compare with GCC's report:
//   ycxx cxx oops.cpp -o oops
//   g++ -std=c++26 oops.cpp -o oops
// Then try passing a number. The diagnostic points to the argument and to the
// addition requirement in Number.
// expect-error: Number
// try-targets: all
// try-actions: syntax compile
template <typename T>
concept Number = requires(T a) { a + a; };

constexpr auto twice(Number auto x) { return x + x; }

struct Point { int x, y; };

int main() {
  return twice(Point{1, 2}).x;
}
