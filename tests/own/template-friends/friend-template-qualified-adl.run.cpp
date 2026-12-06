// CHECKS: read-8 read
#include "../coverage-checks.h"
// [basic.lookup.argdep]/4 finds the friend. The call uses the defaults from
// its namespace's reachable declarations ([dcl.fct.default], [temp.param]).
// XFAIL: clang The qualified namespace friend template is absent from Clang's ADL result.
class Object;
namespace API {
  template<class T> int read(Object, int adjustment = 5);
}

class Object {
  template<class T> friend int API::read(Object, int);
  int value = 3;
};

namespace API {
  template<class T = int> int read(Object object, int adjustment) {
    return object.value + int(T(adjustment));
  }
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("read-8", (read(Object{}) != 8) ? true : false);
  using API::read;
  const int final_status = read(Object{}) - 8;
  checks.check("read", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
