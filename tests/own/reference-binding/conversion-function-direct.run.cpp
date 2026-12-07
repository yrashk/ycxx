// CHECKS: parenthesized static-cast functional-cast c-style-cast namespace-direct cv-qualified
// CHECKS: rvalue-cast standard-conversion
#include "../coverage-checks.h"

// [over.match.ref] admits an explicit conversion function for direct reference initialization.
int value = 42;
struct Explicit {
  constexpr explicit operator int&() const noexcept { return value; }
};
constexpr Explicit source{};
int& global(source);
using Ref = int&;

static_assert(__is_constructible(int&, Explicit));
static_assert(__is_nothrow_constructible(int&, Explicit));
static_assert(!__is_convertible(Explicit, int&));

struct ExplicitRvalue {
  explicit operator int&&() const { return static_cast<int&&>(value); }
};
struct ShortValue { operator short() { return 7; } };

int main() {
  ycxx_test::Checks<8> checks;
  int& parenthesized(source);
  int& named_cast = static_cast<int&>(source);
  int& functional_cast = Ref(source);
  int& c_style_cast = (int&)source;
  const int& qualified(source);
  int&& rvalue = static_cast<int&&>(ExplicitRvalue{});
  int&& converted = ShortValue{};
  checks.fail_if("parenthesized", (&parenthesized != &value) ? true : false);
  checks.fail_if("static-cast", (&named_cast != &value) ? true : false);
  checks.fail_if("functional-cast", (&functional_cast != &value) ? true : false);
  checks.fail_if("c-style-cast", (&c_style_cast != &value) ? true : false);
  checks.fail_if("namespace-direct", (&global != &value) ? true : false);
  checks.fail_if("cv-qualified", (&qualified != &value) ? true : false);
  checks.fail_if("rvalue-cast", (&rvalue != &value) ? true : false);
  checks.fail_if("standard-conversion", (converted != 7) ? true : false);
  checks.report();
  return checks.passed() ? 0 : 1;
}
