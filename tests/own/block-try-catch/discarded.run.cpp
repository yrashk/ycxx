// CHECKS: choose nested
#include "../coverage-checks.h"
// [stmt.if] Discarding the try skips every handler and preserves the enclosing else.
template <class T>
int choose() {
  if constexpr (false)
    try {
      typename T::protected_type value;
      return value;
    } catch (typename T::exception_type value) {
      return value;
    } catch (...) {
      typename T::fallback_type value;
      return value;
    }
  else
    return 17;
}

template <int N>
int nested() {
  if constexpr (N == 1)
    return 23;
  else
    try { throw N; }
    catch (int value) { return value; }
    catch (...) { return 0; }
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.check("choose", bool(choose<int>() == 17));
  checks.check("nested", bool(nested<1>() == 23));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
