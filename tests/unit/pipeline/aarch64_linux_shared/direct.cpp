// A program that defines everything it addresses: its object reaches the default-visible value
// through the GOT (#2022), and the linker gives it the direct address.
#include "inspect.h"
int value = 42;
int* address_of_value() { return &value; }
int main() {
  if (*address_of_value() != 42) return 1;
  return first_address_form(reinterpret_cast<const void*>(&address_of_value)) == 0 ? 0 : 2;
}
