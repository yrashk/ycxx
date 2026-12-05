// [expr.prim.lambda.closure]/8. Constant and runtime calls can both return
// closures whose copied state comes from a nested mutable lambda.
constexpr auto remember = [](int value) {
  return [value] { return value; };
};
constexpr auto combine = [](auto left) {
  return [left](auto right) {
    const int first = left();
    auto adjust = [total = first](int delta) mutable constexpr {
      return total += delta;
    };
    return remember(adjust(right()));
  };
};

constexpr auto base = remember(4);
static_assert(combine(base)(remember(7))() == 11);

int main(int argc, char**) {
  auto value = remember(argc + 4);
  auto first = combine(base)(value);
  auto second = combine(base)(remember(2));
  return first() != argc + 8 || second() != 6 || value() != argc + 4;
}
