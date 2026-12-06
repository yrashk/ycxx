// CHECKS: a-tick-1 b-tick a-tick-3 a-own inits-1 counter-next-id-100 a-next-id
// CHECKS: counter-next-id-102 inits-2 c-peek a-peek o-tick a-tick-4
#include "../coverage-checks.h"
// ι (#291): a static block variable in a member function, or in a static member function, is
// one variable shared by every object of the class and every call ([stmt.dcl]/3,
// [class.mfct]); a non-static member function's static is not per object.
// EXIT: 0
int inits = 0;

int mark(int v) {
  ++inits;
  return v;
}

struct Counter {
  int own;
  int tick() {
    static int shared = mark(0);
    ++own;
    return ++shared;
  }
  static int next_id() {
    static int id = mark(100);
    return id++;
  }
  int peek() const;
};

// Defined outside the class: not inline, the same rule.
int Counter::peek() const {
  static int reads = 0;
  return ++reads + own * 0;
}

struct Other {
  int tick() {
    static int shared = 50;
    return ++shared;
  }
};

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  Counter a{0};
  Counter b{0};
  checks.fail_if("a-tick-1", (a.tick() != 1) ? true : false);
  checks.fail_if("b-tick", (b.tick() != 2) ? true : false);
  checks.fail_if("a-tick-3", (a.tick() != 3) ? true : false);
  checks.fail_if("a-own", (a.own != 2 || b.own != 1) ? true : false);
  checks.fail_if("inits-1", (inits != 1) ? true : false);

  checks.fail_if("counter-next-id-100", (Counter::next_id() != 100) ? true : false);
  checks.fail_if("a-next-id", (a.next_id() != 101) ? true : false);
  checks.fail_if("counter-next-id-102", (Counter::next_id() != 102) ? true : false);
  checks.fail_if("inits-2", (inits != 2) ? true : false);

  const Counter c{0};
  checks.fail_if("c-peek", (c.peek() != 1) ? true : false);
  checks.fail_if("a-peek", (a.peek() != 2) ? true : false);

  Other o;
  checks.fail_if("o-tick", (o.tick() != 51) ? true : false);
  checks.fail_if("a-tick-4", (a.tick() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
