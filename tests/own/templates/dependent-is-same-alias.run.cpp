// CHECKS: is-same-int is-same-int-2
#include "../coverage-checks.h"
// A dependent predicate selects the ordinary bool specialization ([temp.alias], [temp.type], #209).
// EXIT: 0
template<bool B> struct Constant { static constexpr bool value = B; };
template<bool B> using Bool = Constant<B>;
template<class T, class U> using IsSame = Bool<__is_same(T, U)>;

static_assert(IsSame<int, int>::value);
static_assert(!IsSame<int, long>::value);
static_assert(__is_same(IsSame<int, int>, Bool<true>));
static_assert(__is_same(IsSame<int, long>, Bool<false>));
static_assert(!__is_same(IsSame<int, int>, IsSame<int, long>));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.check("is-same-int", bool(IsSame<int, int>::value));
  checks.check("is-same-int-2", bool(!IsSame<int, long>::value));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
