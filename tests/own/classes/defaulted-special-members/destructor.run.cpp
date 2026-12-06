// CHECKS: log-3321 log-54 log-7 t-u log-0
#include "../../coverage-checks.h"
// #157 [class.dtor]: a defaulted destructor destroys its members in reverse order, then its bases.
// EXIT: 0
int log = 0;
template <int N>
struct Ends {
  ~Ends() { log = log * 10 + N; }
};

struct Whole : Ends<1> {
  Ends<2> a;
  Ends<3> b[2];
  int scalar;
  ~Whole() = default;
};

template <class T, class U>
struct Two {
  T t;
  U u;
  constexpr ~Two() = default;
};

class Closed {
  Ends<7> e;
  ~Closed() = default;
public:
  static void destroy(Closed* c) { c->~Closed(); }
  static void use() { Closed c; }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  { Whole w; }
  checks.fail_if("log-3321", (log != 3321) ? true : false);
  log = 0;
  { Two<Ends<4>, Two<int, Ends<5>>> t; }
  checks.fail_if("log-54", (log != 54) ? true : false);
  log = 0;
  Closed::use();
  checks.fail_if("log-7", (log != 7) ? true : false);
  log = 0;
  { Two<int, long> t{1, 2}; checks.fail_if("t-u", (t.u != 2) ? true : false); }
  const int final_status = log == 0 ? 0 : 5;
  checks.check("log-0", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
