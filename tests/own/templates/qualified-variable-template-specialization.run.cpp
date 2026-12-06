// CHECKS: p-value r-eb r-in-depth
#include "../coverage-checks.h"
// #1854: an explicit specialization of a variable template named by a qualified declarator-id, from
// the namespace itself or one enclosing it ([temp.expl.spec]/2, [dcl.meaning.general]/2.3). This is
// how a program opts into `ranges::enable_borrowed_range` ([range.range]/5); libycxx
// `ycxx/core/text_encoding.hpp` does it for `text_encoding::aliases_view`.
namespace r {
template <class T> inline constexpr bool eb = false;
namespace in { template <class T> constexpr int depth = 0; }
}
struct X {};
struct Y {};
template <> inline constexpr bool r::eb<X> = true;
template <> constexpr int r::in::depth<X> = 2;
namespace r { template <> constexpr int in::depth<Y> = 3; }
template <class T> constexpr bool borrowed() { return r::eb<T>; }
static_assert(r::eb<X> && !r::eb<Y> && !r::eb<int>);
static_assert(borrowed<X>() && !borrowed<Y>());
static_assert(r::in::depth<X> == 2 && r::in::depth<Y> == 3 && r::in::depth<int> == 0);
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const bool* p = &r::eb<X>;
  checks.check("p-value", bool(*p));
  checks.check("r-eb", bool(!r::eb<Y>));
  checks.check("r-in-depth", bool(r::in::depth<Y> == 3));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
