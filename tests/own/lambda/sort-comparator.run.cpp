// [expr.prim.lambda.general]/1: use a closure as std::sort's comparator.
// Use arithmetic for the magnitudes while the full draft example awaits <cmath> (#349).
#include <algorithm>

void sort_by_magnitude(float* values, unsigned count) {
  std::sort(values, values + count, [](float a, float b) {
    return (a < 0 ? -a : a) < (b < 0 ? -b : b);
  });
}

int main() {
  float values[] = {3, -4, -1, 2};
  sort_by_magnitude(values, 4);
  return (values[0] == -1 && values[1] == 2 && values[2] == 3 && values[3] == -4) ? 0 : 1;
}
