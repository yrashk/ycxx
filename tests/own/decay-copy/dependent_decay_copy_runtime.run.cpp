// CHECKS: dependent-scalars dependent-array-decay dependent-class-copy
#include "../coverage-checks.h"
template<class T>
auto copy_parens(T value) {
    return auto(value);
}

template<class T>
auto copy_braces(T value) {
    return auto{value};
}

template<class T>
bool copy_once(T initial) {
    T value = initial;
    T parens = auto(value++);
    T braces = auto{value++};
    return parens == initial && braces == initial + 1 && value == initial + 2;
}

using Coverage = ycxx_test::Checks<3>;

int exercise(Coverage& checks) {
    int storage = 7;
    if (checks.fail_if("dependent-scalars", copy_parens(13) != 13 || copy_braces(19) != 19))
      return 1;

    int* parens = copy_parens(&storage);
    int* braces = copy_braces(&storage);
    if (checks.fail_if("dependent-array-decay", parens != &storage || braces != &storage))
      return 2;

    const int final_status = copy_once(23) && copy_once(29L) ? 0 : 3;
    checks.check("dependent-class-copy", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
