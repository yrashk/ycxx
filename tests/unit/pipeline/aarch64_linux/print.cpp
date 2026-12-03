// libycxx's iostreams and the C library's printf with a binary128 long double.
#include <cstdio>
#include <iostream>

int main() {
  long double x = 2.5L;
  std::cout << "hello " << 42 << ' ' << x << '\n';
  std::printf("%.4Lf %Lg\n", x * 3, x / 1000);
  return 0;
}
