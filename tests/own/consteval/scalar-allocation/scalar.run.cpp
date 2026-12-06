// [expr.const.core]: scalar storage can cross function calls in a constant evaluation.
constexpr int* create(int seed) { return new int(seed); }

constexpr int accumulate(int seed) {
  int* first = create(seed);
  int* second = new int{};
  *second += 2;
  int value = *first + *second;
  delete first;
  delete second;
  delete static_cast<int*>(nullptr);
  return value;
}

static_assert(accumulate(40) == 42);

int main() { return accumulate(5) == 7 ? 0 : 1; }
