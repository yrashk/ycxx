// CHECKS: local-and-constant constant-and-volatile volatile-and-prvalue literal-and-local
// CHECKS: comma-equality comma-inequality prvalue-call-equality prvalue-call-inequality
// CHECKS: assignment-left assignment-right
#include "../coverage-checks.h"
using N = decltype(nullptr);

static_assert(N{} == nullptr);
static_assert(!(nullptr != N{}));
constexpr N constant_null = nullptr;
static_assert(constant_null == N{});
static_assert(!(nullptr != constant_null));

constexpr bool compare_volatile_local() {
  volatile N local = nullptr;
  N ordinary = nullptr;
  return local == ordinary && !(ordinary != local);
}
static_assert(compare_volatile_local());

namespace {
N left_object = nullptr;
const N right_object = nullptr;
int left_calls;
int right_calls;

N& left_null() {
  ++left_calls;
  return left_object;
}

const N& right_null() {
  ++right_calls;
  return right_object;
}
}

using Coverage = ycxx_test::Checks<10>;

int exercise(Coverage& checks) {
  N local = nullptr;
  const N constant = nullptr;
  volatile N observed = nullptr;

  checks.check("local-and-constant", !(!(local == constant) || local != constant));
  checks.check("constant-and-volatile", !(!(constant == observed) || observed != constant));
  checks.check("volatile-and-prvalue", !(!(observed == N{}) || nullptr != observed));
  checks.check("literal-and-local", !(!(nullptr == local) || constant != N{}));

  int lhs = 0;
  int rhs = 0;
  const bool equal = (++lhs, local) == (++rhs, observed);
  checks.check("comma-equality", !(!equal || lhs != 1 || rhs != 1));
  const bool unequal = (++lhs, observed) != (++rhs, constant);
  checks.check("comma-inequality", !(unequal || lhs != 2 || rhs != 2));

  const bool calls_equal = left_null() == right_null();
  checks.check("prvalue-call-equality", !(!calls_equal || left_calls != 1 || right_calls != 1));
  const bool calls_unequal = right_null() != left_null();
  checks.check("prvalue-call-inequality", !(calls_unequal || left_calls != 2 || right_calls != 2));

  checks.check("assignment-left", !(!((local = nullptr) == local)));
  checks.check("assignment-right", !(local != (local = nullptr)));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
