// CHECKS: member-constant-default member-constant-override size-default size-override
#include "../coverage-checks.h"
// An explicit call to a generic lambda can use a value-dependent template default.
// [temp.arg.explicit], [temp.deduct.general].
struct Value {
  static constexpr int member = 5;
};

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  auto from_member = []<class T, int N = T::member> { return N; };
  checks.check("member-constant-default", !(from_member.operator()<Value>() != 5));
  checks.check("member-constant-override", !(from_member.operator()<Value, 7>() != 7));

  auto from_size = []<class T, int N = sizeof(T)> { return N; };
  checks.check("size-default", !(from_size.template operator()<char>() != 1));
  checks.check("size-override", !(from_size.template operator()<char, 9>() != 9));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
