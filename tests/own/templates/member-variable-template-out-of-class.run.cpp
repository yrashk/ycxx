// CHECKS: n-w n-read n-store-8 n-store-int
#include "../coverage-checks.h"
// #340: a static data member template of a non-template class declared in the class and
// defined at namespace scope, then used qualified and from a member function defined after it
// ([temp.mem], [class.static.data], [temp.pre]/2).
// EXIT: 0
struct N {
  template <class T> static const int w;
  template <class T> static T store;
  static int read();
};
template <class T> const int N::w = int(sizeof(T)) * 3;
template <class T> T N::store = T(7);
int N::read() { return w<int> + w<char>; }
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("n-w", (N::w<short> != 6) ? true : false);
  checks.fail_if("n-read", (N::read() != 15) ? true : false);
  N::store<int> += 1;
  checks.fail_if("n-store-8", (N::store<int> != 8 || N::store<long> != 7) ? true : false);
  const int final_status = &N::store<int> == &N::store<int> ? 0 : 4;
  checks.check("n-store-int", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
