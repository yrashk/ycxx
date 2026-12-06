// CHECKS: read-api-value-13 read-api-value-15
#include "../coverage-checks.h"
// [dcl.inline]/1 permits inline on a non-defining friend declaration of a
// function template that was previously declared inline.
namespace read_api {
class Counter;
template<class T> inline int value(const Counter&, T);

class Counter {
    int value_ = 11;
    template<class T> friend inline int value(const Counter&, T);
};

template<class T> int value(const Counter& counter, T offset) {
    return counter.value_ + int(offset);
}
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    read_api::Counter counter;
    checks.fail_if("read-api-value-13", (read_api::value(counter, 2) != 13) ? true : false);
    const int final_status = read_api::value(counter, 4L) == 15 ? 0 : 2;
    checks.check("read-api-value-15", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
