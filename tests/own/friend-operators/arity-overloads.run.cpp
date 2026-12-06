// CHECKS: a-value-1 a-value-3 a-value-5 a-value-7 operator-7 operator-10 operator-1 operator-3
// CHECKS: p-value
#include "../coverage-checks.h"
// #1178, [over.unary]/3, [over.inc]: the unary and binary forms of one operator, and the prefix
// and postfix forms of ++ and --, are different overloads, each chosen by the operand count.
// EXIT: 0
namespace n {
struct S {
    int v = 0;
    friend int operator+(const S&) { return 1; }
    friend int operator+(const S&, const S&) { return 2; }
    friend int operator*(const S&) { return 3; }
    friend int operator*(const S&, const S&) { return 4; }
    friend int operator&(const S&) { return 5; }
    friend int operator&(const S&, const S&) { return 6; }
    friend int operator++(S& s) { return 7; }
    friend int operator++(S& s, int) { return 8; }
    friend int operator--(S&, int) { return 9; }
    friend int operator--(S&) { return 10; }
    friend int operator+=(S&, const S&) { return 11; }
};
struct BinaryOnly {
    friend int operator&(const BinaryOnly&, const BinaryOnly&) { return 1; }
};
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
    n::S a, b;
    checks.fail_if("a-value-1", (+a != 1 || a + b != 2) ? true : false);
    checks.fail_if("a-value-3", (*a != 3 || a * b != 4) ? true : false);
    checks.fail_if("a-value-5", (&a != 5 || (a & b) != 6) ? true : false);
    checks.fail_if("a-value-7", (++a != 7 || --a != 10) ? true : false);
    checks.fail_if("operator-7", (operator++(a) != 7 || operator++(a, 0) != 8) ? true : false);
    checks.fail_if("operator-10", (operator--(a) != 10 || operator--(a, 0) != 9) ? true : false);
    checks.fail_if("operator-1", (operator+(a) != 1 || operator+(a, b) != 2 || operator+=(a, b) != 11) ? true : false);
    checks.fail_if("operator-3", (operator*(a) != 3 || operator&(a, b) != 6) ? true : false);
    n::BinaryOnly x;
    n::BinaryOnly* p = &x;
    const int final_status = p == __builtin_addressof(x) && (x & *p) == 1 ? 0 : 9;
    checks.check("p-value", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
