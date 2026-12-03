// ycxx.org/try: a program with a mistake, to see how ycxx reports it. Compare with GCC's report:
//   ycxx cxx oops.cpp -o oops
//   g++ -std=c++26 oops.cpp -o oops
// Then fix it: give `twice` a number. (ycxx names the call it could not resolve; naming the
// candidate and the constraint it failed is #1857.)
// expect-error: twice
template <typename T>
concept Number = requires(T a) { a + a; };

constexpr auto twice(Number auto x) { return x + x; }

struct Point { int x, y; };

int main() {
  return twice(Point{1, 2}).x;
}
