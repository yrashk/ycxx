// CHECKS: from-specialization from-primary
#include "../coverage-checks.h"
// EXIT: 0
namespace Outer {
template<class T> inline constexpr bool flag = false;
template<> inline constexpr bool flag<int> = true;
}

template<bool> struct Tag {};
template<class T> using Signature = Tag<!::Outer::flag<T>>;

int choose(Signature<int>*) { return 19; }
int choose(Signature<long>*) { return 23; }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    int from_specialization = choose(static_cast<Tag<false>*>(nullptr));
    int from_primary = choose(static_cast<Tag<true>*>(nullptr));
    checks.check("from-specialization", bool(from_specialization == 19));
    checks.check("from-primary", bool(from_primary == 23));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
