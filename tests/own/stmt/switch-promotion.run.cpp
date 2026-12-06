// CHECKS: on-bool-10 on-bool-11 on-uchar-1 on-uchar-2 on-uchar-3 on-uchar-negative-1 on-short-1
// CHECKS: on-short-2 on-short-3 on-char-arith-1 on-char-arith-negative-1
#include "../coverage-checks.h"
// #337 (ι): the condition undergoes integral promotions and the case values are converted to the
// promoted type ([stmt.switch]/2, /5, [conv.prom]): bool, unsigned char, short and char
// conditions compare as int.
// EXIT: 0
int on_bool(bool b) {
  switch (b) {
    case 0: return 10;
    case 1: return 11;
  }
  return -1;
}

int on_uchar(unsigned char c) {
  switch (c) {
    case 200: return 1;
    case 255: return 2;
    case 0: return 3;
  }
  return -1;
}

int on_short(short s) {
  switch (s) {
    case -30000: return 1;
    case 30000: return 2;
    case 'x': return 3;
  }
  return -1;
}

int on_char_arith(char c) {
  switch (c + 1) {
    case 'b': return 1;
    case 256: return 2;
  }
  return -1;
}

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("on-bool-10", (on_bool(false) != 10) ? true : false);
  checks.fail_if("on-bool-11", (on_bool(true) != 11) ? true : false);
  unsigned char big = 200;
  checks.fail_if("on-uchar-1", (on_uchar(big) != 1) ? true : false);
  checks.fail_if("on-uchar-2", (on_uchar(255) != 2) ? true : false);
  checks.fail_if("on-uchar-3", (on_uchar(0) != 3) ? true : false);
  checks.fail_if("on-uchar-negative-1", (on_uchar(1) != -1) ? true : false);
  short neg = -30000;
  checks.fail_if("on-short-1", (on_short(neg) != 1) ? true : false);
  checks.fail_if("on-short-2", (on_short(30000) != 2) ? true : false);
  checks.fail_if("on-short-3", (on_short('x') != 3) ? true : false);
  checks.fail_if("on-char-arith-1", (on_char_arith('a') != 1) ? true : false);
  checks.fail_if("on-char-arith-negative-1", (on_char_arith('c') != -1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
