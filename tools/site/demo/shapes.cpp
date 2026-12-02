// ycxx.org's demo: edited in vim while ycxx rebuilds it.
struct Circle { int r; };
struct Square { int side; };

template <typename T> constexpr T square(T x) { return x * x; }

int area(Circle c) { return 3 * square(c.r); }
int area(Square s) { return square(s.side); }

static_assert(square(7) == 49);

int main() {
  int total = 0;
  for (int r = 1; r <= 3; ++r)
    total += area(Circle{r}) + area(Square{r});
  return total == 56 ? 0 : 1;  // 3 * 14 + 14
}
