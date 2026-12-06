// CHECKS: r-value seen-alive alive-0 made-2 token alive-0-2 made-1 alive-2 ref-value alive-0-3
#include "../coverage-checks.h"
// δ s3 (#86): a temporary is destroyed at the end of the full-expression that creates it, after
// the call it is passed to has returned; `S s = S(…)` creates no extra temporary; a temporary
// bound to a local const reference lives as long as the reference
// ([class.temporary], [intro.execution] full-expression, [dcl.init.general]).
// EXIT: 0
int alive = 0;
int made = 0;

struct Token {
  int v;
  Token(int x) : v(x) { ++alive; ++made; }
  ~Token() { --alive; }
  int value() const { return v; }
};

int seen_alive = -1;

int use(const Token& t) {
  seen_alive = alive;
  return t.value();
}

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  int r = use(Token(5)) + use(Token(6));
  checks.fail_if("r-value", (r != 11) ? true : false);
  checks.fail_if("seen-alive", (seen_alive < 1) ? true : false);  // the argument was alive during the call
  checks.fail_if("alive-0", (alive != 0) ? true : false);      // both gone by the end of the statement
  checks.fail_if("made-2", (made != 2) ? true : false);

  checks.fail_if("token", (Token(7).value() != 7) ? true : false);
  checks.fail_if("alive-0-2", (alive != 0) ? true : false);

  made = 0;
  {
    Token t = Token(8);  // initialized directly ([dcl.init.general]): one object
    checks.fail_if("made-1", (made != 1 || alive != 1) ? true : false);
    const Token& ref = Token(9);
    checks.fail_if("alive-2", (alive != 2) ? true : false);
    checks.fail_if("ref-value", (ref.value() != 9) ? true : false);
  }
  checks.fail_if("alive-0-3", (alive != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
