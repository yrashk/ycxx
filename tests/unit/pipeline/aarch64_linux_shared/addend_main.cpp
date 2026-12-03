#include "inspect.h"
extern "C" long table[3] = {1, 2, 3};
extern "C" long* second();
int main() {
  if (*second() != 2) return 1;
  return first_address_form(reinterpret_cast<const void*>(&second)) == 0 ? 0 : 2;
}
