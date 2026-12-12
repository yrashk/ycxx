// #3717: `auto x = {…}` deduces std::initializer_list<U> only when every element deduces the
// same U; `{}` deduces nothing ([dcl.type.auto.deduct]/2.1, [temp.deduct.call]/1).
#include <initializer_list>

int main() {
  auto mixed = {1, 2.0}; //! error
  auto empty = {}; //! error
  return 0;
}
