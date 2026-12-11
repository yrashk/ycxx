// CHECKS: joined-reference-capture joined-copy-capture joined-function
#include "../coverage-checks.h"
// #3715: `std::thread` asks whether its capturing closure argument is assignable
// ([expr.prim.lambda.closure]/13: its copy assignment is deleted) and runs it. With a function,
// it asks whether a `void (&)()` binds a temporary ([dcl.init.ref]/5: never).
// EXIT: 0
// XFAIL: ycxx `std::thread` reaches `invoke`, whose `decltype(call(f, a...))` return type stays dependent at symbol formation (#1115)
#include <thread>

static int calls;
static void count() { ++calls; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int x = 0;
  std::thread by_reference([&] { x = 1; });
  by_reference.join();
  int status = checks.fail_if("joined-reference-capture", x != 1);
  int seen = 0;
  const int value = 7;
  std::thread by_copy([value, &seen] { seen = value; });
  by_copy.join();
  status |= checks.fail_if("joined-copy-capture", seen != 7);
  std::thread by_function(count);
  by_function.join();
  status |= checks.fail_if("joined-function", calls != 1);
  return status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
