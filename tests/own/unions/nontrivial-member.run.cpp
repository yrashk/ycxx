// CHECKS: aggregate-owner-value destructions-10 active-owner-value destructions-310
#include "../coverage-checks.h"
// #203: a written union destructor never destroys the active member implicitly.
// [class.base.init]: a union constructor initializes just its selected member.
// EXIT: 0
int constructions;
int destructions;

struct Resource {
  int value;
  Resource(int n) noexcept : value(n) { ++constructions; }
  Resource(const Resource&) = delete;
  ~Resource() noexcept { destructions += value; }
};

union Aggregate {
  Resource owner;
  long fallback;
  ~Aggregate() noexcept { destructions += 10; }
};

union Choice {
  Resource owner;
  long fallback;
  Choice() noexcept {}
  Choice(int n) noexcept : owner{n} {}
  Choice(long n) : fallback(n) {}
  ~Choice() noexcept { destructions += 100; }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  {
    Aggregate aggregate{Resource{9}};
    checks.fail_if("aggregate-owner-value", (aggregate.owner.value != 9 || constructions != 1) ? true : false);
  }
  checks.fail_if("destructions-10", (destructions != 10) ? true : false);
  {
    Choice active(42);
    Choice inactive(5L);
    Choice empty;
    empty.fallback = 7;
    checks.fail_if("active-owner-value", (active.owner.value != 42 || inactive.fallback != 5 || empty.fallback != 7 || constructions != 2) ? true : false);
  }
  const int final_status = destructions != 310;
  checks.check("destructions-310", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
