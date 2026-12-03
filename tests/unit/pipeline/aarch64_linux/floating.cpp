// Floating-point arithmetic, comparisons and conversions.
double scale(double x, double y) { return x * y - x / y; }
float fma_like(float a, float b, float c) { return a * b + c; }
long truncate(double x) { return static_cast<long>(x); }
double widen(float x) { return x; }
unsigned long to_unsigned(double x) { return static_cast<unsigned long>(x); }

int main() {
  if (scale(3.0, 2.0) != 4.5) return 1;
  if (fma_like(1.5f, 2.0f, 0.25f) != 3.25f) return 2;
  if (truncate(-7.9) != -7 || truncate(1e10) != 10000000000L) return 3;
  if (widen(0.1f) == 0.1) return 4;
  if (to_unsigned(1.8e19) != 18000000000000000000UL) return 5;
  double sum = 0;
  for (int i = 1; i <= 100; ++i) sum += 1.0 / i;
  if (sum < 5.18 || sum > 5.19) return 6;
  float f = 16.0f;
  if (!(f > 15.5f) || f < 16.0f || f != 16.0f) return 7;
  return 0;
}
