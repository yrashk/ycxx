// CHECKS: bang buffer-0 std-strlen std-memcmp
#include "../coverage-checks.h"
// #1890: <cstring> through libycxx, whose std::memset_explicit (a template, parsed where the
// header is included) is an empty GNU asm statement with an input operand and a memory clobber.
// STDOUT: ycxx
#include <cstdio>
#include <cstring>

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  char buffer[16];
  std::strcpy(buffer, "ycxx!");
  char* bang = std::strchr(buffer, '!');
  if (checks.fail_if("bang", bool(!bang)))
    return 1;
  *bang = '\0';
  std::puts(buffer);
  std::memset(buffer, 0, sizeof buffer);
  checks.check("buffer-0", bool(buffer[0] == 0));
  checks.check("std-strlen", bool(std::strlen(buffer) == 0));
  checks.check("std-memcmp", bool(std::memcmp(buffer, buffer + 8, 8) == 0));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
