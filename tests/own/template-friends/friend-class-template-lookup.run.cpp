// CHECKS: m-reader constant
#include "../coverage-checks.h"
// [temp.friend]/1, [dcl.type.elab]/4, [namespace.udecl]: a friend class template's unqualified
// name is looked up in the innermost enclosing namespace, which includes what its
// using-declarations introduce; a template it first declares, from a class template and with a
// non-type parameter whose type is another of its parameters, is the one declared there later.
namespace m {
template <class> class Reader;
}
using m::Reader;

struct Account {
    template <class>
    friend class Reader;

private:
    int balance = 1;
};

namespace m {
template <class T>
class Reader {
public:
    int peek(const Account& a) { return a.balance; }
};
}

template <class T>
struct Holder {
    template <class U, U N>
    friend class Constant;

private:
    int value = 2;
};

template <class U, U N>
struct Constant {
    template <class H>
    int read(const H& h) { return h.value + int(N); }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    checks.fail_if("m-reader", (m::Reader<int>{}.peek(Account{}) != 1) ? true : false);
    checks.fail_if("constant", (Constant<int, 3>{}.read(Holder<long>{}) != 5) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
