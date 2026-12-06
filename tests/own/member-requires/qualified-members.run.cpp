// CHECKS: wi-get cwi-get nc-get wi-ref q-4 nc-ref q-5
#include "../coverage-checks.h"
// #1417 [class.mem.general], [dcl.decl.general], [over.match.viable], [over.match.funcs]:
// const-qualified and ref-qualified member functions with trailing requires-clauses; the
// requires-clause follows the cv- and ref-qualifiers, and an unsatisfied overload is skipped
// even when its qualifiers would match the object better.
template<class T> concept Wide = sizeof(T) >= 4;

template<class T>
struct Q {
  int get() const requires Wide<T> { return 1; }
  int get() requires (!Wide<T>) { return 2; }

  int ref() & requires Wide<T> { return 3; }
  int ref() && requires Wide<T> { return 4; }
  int ref() const & { return 5; }
};

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Q<int> wi;
  Q<char> nc;
  const Q<int> cwi{};
  checks.fail_if("wi-get", (wi.get() != 1) ? true : false);    // only the const overload is viable
  checks.fail_if("cwi-get", (cwi.get() != 1) ? true : false);
  checks.fail_if("nc-get", (nc.get() != 2) ? true : false);
  checks.fail_if("wi-ref", (wi.ref() != 3) ? true : false);
  checks.fail_if("q-4", (Q<int>{}.ref() != 4) ? true : false);
  checks.fail_if("nc-ref", (nc.ref() != 5) ? true : false);    // & and && are unsatisfied for char
  checks.fail_if("q-5", (Q<char>{}.ref() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
