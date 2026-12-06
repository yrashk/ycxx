// CHECKS: implicit-second-value conditional-second-value explicit-member-second-value
// CHECKS: array-second-0-value bound-member
#include "../../coverage-checks.h"
// [dcl.init.aggr]/6: omission may use a non-explicit default constructor.
struct ImplicitDefault {
  int value;
  constexpr ImplicitDefault() noexcept : value(7) {}
};

struct ConditionalDefault {
  int value;
  template<class T = char>
  explicit(sizeof(T) > 1) ConditionalDefault() noexcept : value(8) {}
};

struct ExplicitDefault {
  int value;
  explicit ExplicitDefault() noexcept : value(9) {}
};

struct ImplicitRecord {
  int first;
  ImplicitDefault second;
};

struct ConditionalRecord {
  int first;
  ConditionalDefault second;
};

struct ExplicitRecord {
  int first;
  ExplicitDefault second;
};

struct ArrayRecord {
  int first;
  ImplicitDefault second[2];
};

struct ReferenceRecord {
  int& member;
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  ImplicitRecord implicit{1};
  ConditionalRecord conditional{1};
  ExplicitRecord explicit_member{1, ExplicitDefault{}};
  ArrayRecord array{1};
  int referent = 10;
  ReferenceRecord bound{referent};
  checks.fail_if("implicit-second-value", (implicit.second.value != 7) ? true : false);
  checks.fail_if("conditional-second-value", (conditional.second.value != 8) ? true : false);
  checks.fail_if("explicit-member-second-value", (explicit_member.second.value != 9) ? true : false);
  checks.fail_if("array-second-0-value", (array.second[0].value != 7 || array.second[1].value != 7) ? true : false);
  const int final_status = &bound.member == &referent ? 0 : 5;
  checks.check("bound-member", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
