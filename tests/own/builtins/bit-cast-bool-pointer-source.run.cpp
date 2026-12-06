// CHECKS: bit-cast bits joined
#include "../coverage-checks.h"
// [bit.cast] (#328): a `bool` source gives its byte and an object pointer source its address,
// as libycxx's `<atomic>` reads them for `atomic<bool>` and `atomic<T*>` (`__atomic_const_same`).
// A `bool` is also a constant source; a pointer is not ([bit.cast]/3).
// EXIT: 0
struct Byte { unsigned char b[1]; };
struct Address { unsigned char b[sizeof(void*)]; };

static_assert(__builtin_bit_cast(unsigned char, true) == 1);
static_assert(__builtin_bit_cast(Byte, false).b[0] == 0);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks, int argc, char**) {
  const bool yes = argc == 1;
  checks.fail_if("bit-cast", (__builtin_bit_cast(unsigned char, yes) != 1 || __builtin_bit_cast(Byte, !yes).b[0] != 0) ? true : false);

  int array[2] = {1, 2};
  int* const p = array + 1;
  const unsigned long long bits = __builtin_bit_cast(unsigned long long, p);
  checks.fail_if("bits", (bits != reinterpret_cast<unsigned long long>(p)) ? true : false);
  const Address bytes = __builtin_bit_cast(Address, p);
  unsigned long long joined = 0;
  for (unsigned i = 0; i < sizeof bytes.b; ++i) joined |= static_cast<unsigned long long>(bytes.b[i]) << (8 * i);
  checks.fail_if("joined", (joined != bits) ? true : false);
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
