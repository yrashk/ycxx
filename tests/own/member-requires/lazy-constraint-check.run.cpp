// CHECKS: l-safe lazy sizeof-lazy
#include "../coverage-checks.h"
// #1417 [temp.inst], [temp.constr.atomic]: the requires-clause of a member function is not
// instantiated with the class; it is checked only when the member is a candidate. A member
// whose constraint check would be a hard error for this T (instantiating `Explodes<T>` fails
// a static_assert) does not break instantiating the class or calling other members.
template<class T>
struct Explodes {
  static_assert(sizeof(T) == 0, "instantiated");
  static constexpr bool value = true;
};

template<class T>
struct Lazy {
  T v;
  int trap() requires Explodes<T>::value { return 1; }
  int safe() const { return int(v) + 1; }
  static int also_safe() { return 7; }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Lazy<int> l{4};
  checks.fail_if("l-safe", (l.safe() != 5) ? true : false);
  checks.fail_if("lazy", (Lazy<int>::also_safe() != 7) ? true : false);
  const int final_status = sizeof(Lazy<char>) == sizeof(char) ? 0 : 3;
  checks.check("sizeof-lazy", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
