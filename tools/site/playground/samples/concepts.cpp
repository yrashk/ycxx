// ycxx.org/try: concepts, variadic templates, fold expressions and consteval, all checked at
// compile time by ycxx's constant evaluator, then run.
//   ycxx cxx concepts.cpp -o concepts && ./concepts
// expect-output: sum = 15, product = 120, mean of 2 4 6 8 = 5
#include <cstdio>

template <typename T>
concept Number = requires(T a, T b) {
  a + b;
  a * b;
  T{0};
};

template <Number... Ts> constexpr auto sum(Ts... xs) { return (xs + ... + 0); }
template <Number... Ts> constexpr auto product(Ts... xs) { return (xs * ... * 1); }

consteval int mean(auto... xs) { return sum(xs...) / static_cast<int>(sizeof...(xs)); }

struct Range { int first; int last; };

constexpr int total(Range r) {
  int t = 0;
  for (int i = r.first; i <= r.last; ++i) t += i;
  return t;
}

static_assert(sum(1, 2, 3, 4, 5) == 15);
static_assert(product(1, 2, 3, 4, 5) == 120);
static_assert(total({.first = 1, .last = 5}) == sum(1, 2, 3, 4, 5));
static_assert(!Number<void*>);

int main() {
  std::printf("sum = %d, product = %d, mean of 2 4 6 8 = %d\n",
              sum(1, 2, 3, 4, 5), product(1, 2, 3, 4, 5), mean(2, 4, 6, 8));
}
