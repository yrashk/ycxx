// #776: <iostream> input through std::cin, compiled by ycxx and linked with libycxx's runtime.
// std::cin reads from an in-memory buffer, so the test does not depend on the driver's stdin.
// Covers formatted input of int, long and std::string (num_get, the istream sentry), a stream
// tested as bool through basic_ios's inherited explicit operator bool (#1891), and end of input.
// REQUIRES: darwin
// PARITY: #1905 Linux <iostream> does not build yet
// STDOUT: sum 42 word hello
// STDOUT: eof
#include <iostream>
#include <streambuf>
#include <string>

struct memory_buf : std::streambuf {
  explicit memory_buf(char* b, char* e) { setg(b, b, e); }
};

int main() {
  char text[] = "40 2 hello";
  memory_buf buf(text, text + sizeof text - 1);
  std::cin.rdbuf(&buf);
  int x;
  long y;
  std::string w;
  if (!(std::cin >> x >> y >> w)) return 1;
  std::cout << "sum " << x + y << " word " << w << '\n';
  int z;
  if (std::cin >> z) return 2;
  std::cout << (std::cin.eof() ? "eof" : "not eof") << std::endl;
  return 0;
}
