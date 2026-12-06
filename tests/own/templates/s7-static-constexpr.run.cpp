// CHECKS: v w-get r-value k width
#include "../coverage-checks.h"
// ζ s7 (#88): a class template's static constexpr data members, of dependent type or with a
// value-dependent initializer, have their value in each specialization and are usable in constant
// expressions; one that is odr-used has a definition ([class.static.data]/4, [temp.inst]/3).
// EXIT: 0
template<class T> struct V { static constexpr T one = T(1); static constexpr T two = one + one; };
template<class T> struct W { static constexpr int n = sizeof(T); int get() const { return n; } static int sget() { return n * 2; } };
template<class T> struct K { static const int k = 7; static constexpr bool b = V<T>::two == 2; };
template<class T> struct I { static constexpr int width = 0; };
template<> struct I<int> { static constexpr int width = 32; };
template<class T> int width() { return I<T>::width; }
static_assert(V<char>::two == 2 && W<short>::n == 2 && I<char>::width == 0 && I<int>::width == 32);
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  W<int> w;
  const int& r = W<long>::n;
  const int* p = &V<int>::two;
  checks.fail_if("v", (V<char>::two != 2 || V<long>::one != 1) ? true : false);
  checks.fail_if("w-get", (w.get() != 4 || W<short>::sget() != 4) ? true : false);
  checks.fail_if("r-value", (r != 8 || *p != 2) ? true : false);
  checks.fail_if("k", (K<int>::k != 7 || !K<int>::b) ? true : false);
  const int final_status = width<int>() == 32 && width<long>() == 0 ? 0 : 5;
  checks.check("width", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
