// CHECKS: on-int-100 on-int-107 on-int-108 on-int-negative-1 on-char-1 on-char-26 on-char-10
// CHECKS: on-char-negative-1 on-unsigned-1 on-unsigned-2 on-unsigned-3 on-unsigned-negative-1
// CHECKS: on-long-1 on-long-2 on-long-3 on-long-negative-1 on-color-1 on-color-2 on-color-3
// CHECKS: on-shape-1 on-shape-2 on-shape-3 on-shape-negative-1
#include "../coverage-checks.h"
// #337 (ι): switch on conditions of type int, char, unsigned, long, an unscoped and a scoped
// enumeration ([stmt.switch]/2, /5).
// EXIT: 0
enum Color { Red, Green, Blue };
enum class Shape { Circle = 10, Square = 20, Triangle = 30 };

int on_int(int v) {
  switch (v) {
    case 0: return 100;
    case 7: return 107;
    case 1000000: return 108;
  }
  return -1;
}

int on_char(char c) {
  switch (c) {
    case 'a': return 1;
    case 'z': return 26;
    case '\n': return 10;
  }
  return -1;
}

int on_unsigned(unsigned u) {
  switch (u) {
    case 0u: return 1;
    case 4000000000u: return 2;
    case 5: return 3;
  }
  return -1;
}

int on_long(long l) {
  switch (l) {
    case 3L: return 1;
    case -3L: return 2;
    case 2000000000L: return 3;
  }
  return -1;
}

int on_color(Color c) {
  switch (c) {
    case Red: return 1;
    case Green: return 2;
    case Blue: return 3;
  }
  return -1;
}

int on_shape(Shape s) {
  switch (s) {
    case Shape::Circle: return 1;
    case Shape::Square: return 2;
    case Shape::Triangle: return 3;
  }
  return -1;
}

using Coverage = ycxx_test::Checks<23>;

static int exercise(Coverage& checks) {
  checks.fail_if("on-int-100", (on_int(0) != 100) ? true : false);
  checks.fail_if("on-int-107", (on_int(7) != 107) ? true : false);
  checks.fail_if("on-int-108", (on_int(1000000) != 108) ? true : false);
  checks.fail_if("on-int-negative-1", (on_int(8) != -1) ? true : false);
  checks.fail_if("on-char-1", (on_char('a') != 1) ? true : false);
  checks.fail_if("on-char-26", (on_char('z') != 26) ? true : false);
  checks.fail_if("on-char-10", (on_char('\n') != 10) ? true : false);
  checks.fail_if("on-char-negative-1", (on_char('b') != -1) ? true : false);
  checks.fail_if("on-unsigned-1", (on_unsigned(0) != 1) ? true : false);
  checks.fail_if("on-unsigned-2", (on_unsigned(4000000000u) != 2) ? true : false);
  checks.fail_if("on-unsigned-3", (on_unsigned(5) != 3) ? true : false);
  checks.fail_if("on-unsigned-negative-1", (on_unsigned(6) != -1) ? true : false);
  checks.fail_if("on-long-1", (on_long(3) != 1) ? true : false);
  checks.fail_if("on-long-2", (on_long(-3) != 2) ? true : false);
  checks.fail_if("on-long-3", (on_long(2000000000L) != 3) ? true : false);
  checks.fail_if("on-long-negative-1", (on_long(4) != -1) ? true : false);
  checks.fail_if("on-color-1", (on_color(Red) != 1) ? true : false);
  checks.fail_if("on-color-2", (on_color(Green) != 2) ? true : false);
  checks.fail_if("on-color-3", (on_color(Blue) != 3) ? true : false);
  checks.fail_if("on-shape-1", (on_shape(Shape::Circle) != 1) ? true : false);
  checks.fail_if("on-shape-2", (on_shape(Shape::Square) != 2) ? true : false);
  checks.fail_if("on-shape-3", (on_shape(Shape::Triangle) != 3) ? true : false);
  checks.fail_if("on-shape-negative-1", (on_shape(static_cast<Shape>(15)) != -1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
