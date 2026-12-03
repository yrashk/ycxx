// #1891: a stream tests as bool through `explicit operator bool`, which basic_ostream inherits
// from its virtual base basic_ios ([class.conv.fct]/9, [conv.general]/4).
// REQUIRES: darwin
// PARITY: #468 the Linux header matrix has not reached <iostream>
// STDOUT: 1
#include <iostream>
bool written(std::ostream& o) {
  if (o << 1 << '\n') return true;
  return false;
}
bool failed(std::ostream& o) { return !o; }
int main() { return written(std::cout) && !failed(std::cout) && std::cout ? 0 : 1; }
