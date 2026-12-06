// [expr.const.core]: an array allocation can be used and released in the same evaluation.
constexpr int sum() {
  int* data = new int[2];
  data[0] = 12;
  data[1] = 30;
  int value = data[0] + data[1];
  delete[] data;
  return value;
}

static_assert(sum() == 42);
