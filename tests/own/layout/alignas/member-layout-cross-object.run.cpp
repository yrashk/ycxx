// CHECKS: sizeof-envelope reinterpret-cast automatic-slots-1-tag
#include "../../coverage-checks.h"
// [dcl.align], [basic.align]: a class with an aligned member class of a class template and an
// aligned pack member, laid out alike by both objects (#303).
// PEER: member-layout-provider.cpp
// EXIT: 0
template <class T> struct Slots {
  struct alignas(T) Slot { char tag; };
};
template <class... T> struct Packed {
  char lead;
  alignas(T...) char value;
};
struct alignas(16) Sixteen { char c; };

struct Envelope {
  char lead;
  Slots<Sixteen>::Slot slots[2];
  Packed<short, long> packed;
  char tail;
};

extern "C" int inspect(const Envelope* value);
extern "C" void fill(Envelope* value);
Envelope global;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Envelope automatic;
  fill(&global);
  fill(&automatic);
  if (int error = inspect(&global)) return error;
  if (int error = inspect(&automatic)) return 10 + error;
  checks.fail_if("sizeof-envelope", (sizeof(Envelope) != 80 || alignof(Envelope) != 16) ? true : false);
  checks.fail_if("reinterpret-cast", (reinterpret_cast<unsigned long>(&automatic.tail) - reinterpret_cast<unsigned long>(&automatic) != 64) ? true : false);
  const int final_status = automatic.slots[1].tag == 7 && automatic.packed.value == 8 ? 0 : 22;
  checks.check("automatic-slots-1-tag", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
