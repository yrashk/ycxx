// CHECKS: pointer pointer-size h-tag
#include "../coverage-checks.h"
// The resolved class is the ordinary base subobject used for layout and conversions (#308).
// EXIT: 0
struct Payload { int size; };
template<class T> struct Holder : T { int tag; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Holder<Payload> h{{7}, 11};
  Payload* pointer = &h;
  Payload& reference = h;
  checks.check("pointer", bool(pointer == &reference));
  checks.check("pointer-size", bool(pointer->size == 7));
  checks.check("h-tag", bool(h.tag == 11));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
