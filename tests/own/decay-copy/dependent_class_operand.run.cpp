// CHECKS: dependent-parenthesized-copy dependent-braced-copy dependent-prvalue-elision
// CHECKS: dependent-source-independence
#include "../coverage-checks.h"
// [expr.type.conv]/1, [temp.dep.expr] (#286): a dependent class operand in a function
// template body copies when the body is instantiated.
int copies = 0;

struct Counted {
    int value;
    Counted(int v) : value(v) {}
    Counted(const Counted& other) : value(other.value) { ++copies; }
};

template<class T>
T copy_parens(const T& value) { return auto(value); }

template<class T>
T copy_braces(T& value) { return auto{value}; }

template<class T>
T fresh(int v) { return auto(T(v)); }

template<class T>
bool distinct(T& value) {
    auto copy = auto(value);
    copy.value += 1;
    return copy.value == value.value + 1;
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
    Counted c(5);
    if (checks.fail_if("dependent-parenthesized-copy", copy_parens(c).value != 5 || copies != 1))
      return 1;
    if (checks.fail_if("dependent-braced-copy", copy_braces(c).value != 5 || copies != 2))
      return 2;
    if (checks.fail_if("dependent-prvalue-elision", fresh<Counted>(6).value != 6 || copies != 2))
      return 3;
    if (checks.fail_if("dependent-source-independence", !distinct(c) || c.value != 5 || copies != 3))
      return 4;
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
