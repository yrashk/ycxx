// ycxx.org/try: the first program. Build it with ycxx and with GCC, and compare.
//   ycxx cxx hello.cpp -o hello && ./hello
//   g++ -std=c++26 hello.cpp -o hello-gcc && ./hello-gcc
// expect-output: Hello from ycxx's playground: 6 * 7 = 42
#include <cstdio>

constexpr int answer = 6 * 7;

int main() {
  std::printf("Hello from ycxx's playground: 6 * 7 = %d\n", answer);
  return answer == 42 ? 0 : 1;
}
