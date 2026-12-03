// provider.cpp's client, built by ycxx and by GCC. Its own definitions of which() and
// hidden_which() replace the library's default-visible one only. With an argument, it also checks
// how its own code and the library's form the addresses of their own data.
#include "inspect.h"
extern int counter;
int api();
int api_hidden();
void bump();
int read_counter();
int via_pointer();
int call_host();
int read_hidden();
int which() { return 2; }
int hidden_which() { return 2; }
int host_value() { return 41; }
int own_data = 11;
int* own_address() { return &own_data; }
int main(int argc, char**) {
  if (api() != 2) return 1;
  if (api_hidden() != 1) return 2;
  bump();
  if (counter != 6 || read_counter() != 6) return 3;
  counter = 9;
  if (read_counter() != 9) return 4;
  if (via_pointer() != 27) return 5;
  if (call_host() != 42) return 6;
  if (read_hidden() != 3) return 7;
  if (*own_address() != 11) return 8;
  if (argc > 1 && first_address_form(reinterpret_cast<const void*>(&own_address)) != 0) return 9;
  if (argc > 1 && first_address_form(reinterpret_cast<const void*>(&read_hidden)) != 0) return 10;
  return 0;
}
