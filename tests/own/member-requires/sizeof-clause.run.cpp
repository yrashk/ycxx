// CHECKS: bytes-1 bytes-2 bytes-4 bytes-4-2 bytes-8
#include "../coverage-checks.h"
// #1417 [dcl.decl.general], [temp.constr.atomic], [over.match.viable]: a trailing
// requires-clause that is a parenthesized `sizeof` comparison (an atomic constraint) and a
// conjunction of two such atomic constraints.
template<class T>
struct Bytes {
  static int size_class() requires (sizeof(T) == 1) { return 1; }
  static int size_class() requires (sizeof(T) == 2) { return 2; }
  static int size_class() requires (sizeof(T) > 2) && (sizeof(T) <= 4) { return 4; }
  static int size_class() requires (sizeof(T) > 4) { return 8; }
};

struct Five { char c[5]; };

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("bytes-1", (Bytes<char>::size_class() != 1) ? true : false);
  checks.fail_if("bytes-2", (Bytes<short>::size_class() != 2) ? true : false);
  checks.fail_if("bytes-4", (Bytes<char[3]>::size_class() != 4) ? true : false);
  checks.fail_if("bytes-4-2", (Bytes<int>::size_class() != 4) ? true : false);
  checks.fail_if("bytes-8", (Bytes<Five>::size_class() != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
