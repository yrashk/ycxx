// CHECKS: length offset
#include "../coverage-checks.h"
using Size = decltype(sizeof(0));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks, int argc, char** argv) {
  char text[] = "xabc";
  text[2] = argc > 1 ? argv[1][0] : '\0';

  const Size start = argc < 3 ? 1 : 2;
  const Size stop = text[2] == '\0' ? 2 : 4;
  Size offset = start;
  const Size length = __builtin_strlen(text + offset++);
  checks.check("length", bool(length == stop - start));
  checks.check("offset", bool(offset == start + 1));
  return 0;
}

int main(int argc, char** argv) {
  Coverage checks;
  const int status = exercise(checks, argc, argv);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
