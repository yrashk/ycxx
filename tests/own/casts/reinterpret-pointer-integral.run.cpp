// CHECKS: pointer-calls peer-object-pointer integer-calls items-1 qualified-bits
// CHECKS: peer-void-pointer reinterpret-cast-peer-void-bits
#include "../coverage-checks.h"
// #199, [expr.reinterpret.cast]: compare each direction separately with the native mapping.
// Use live interior pointers so the check also observes high address bits and element offsets.
// PEER: reinterpret-pointer-integral-peer.cpp
// EXIT: 0
unsigned long peer_object_bits(int*);
int* peer_object_pointer(unsigned long);
long long peer_void_bits(const volatile void*);
const volatile void* peer_void_pointer(long long);

int* counted_pointer(int* p, int& calls) {
  ++calls;
  return p;
}

unsigned long counted_bits(unsigned long bits, int& calls) {
  ++calls;
  return bits;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int items[3] = {7, 31, 54};
  int* interior = items + 1;
  int pointer_calls = 0;
  unsigned long bits = reinterpret_cast<unsigned long>(counted_pointer(interior, pointer_calls));
  checks.fail_if("pointer-calls", (pointer_calls != 1 || bits != peer_object_bits(interior)) ? true : false);
  checks.fail_if("peer-object-pointer", (peer_object_pointer(bits) != interior) ? true : false);

  int integer_calls = 0;
  int* restored = reinterpret_cast<int*>(counted_bits(peer_object_bits(interior), integer_calls));
  checks.fail_if("integer-calls", (integer_calls != 1 || restored != interior || *restored != 31) ? true : false);
  *restored = 62;
  checks.fail_if("items-1", (items[1] != 62) ? true : false);

  const volatile void* qualified = items + 2;
  long long qualified_bits = reinterpret_cast<long long>(qualified);
  checks.fail_if("qualified-bits", (qualified_bits != peer_void_bits(qualified)) ? true : false);
  checks.fail_if("peer-void-pointer", (peer_void_pointer(qualified_bits) != qualified) ? true : false);
  checks.fail_if("reinterpret-cast-peer-void-bits", (reinterpret_cast<const volatile void*>(peer_void_bits(qualified)) != qualified) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
