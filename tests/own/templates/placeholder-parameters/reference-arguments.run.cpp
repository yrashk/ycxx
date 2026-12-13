// CHECKS: mutable-reference callable-reference
#include "../../coverage-checks.h"

// [temp.param], [temp.arg.nontype], [temp.type], #1401.
struct Callable {
  constexpr int operator()() const { return 42; }
};
inline constexpr Callable callable, other;
inline constexpr const Callable& alias = callable;
int number = 9;

template <const Callable& F> constexpr int typed() { return F(); }
template <const auto& F> constexpr int deduced() { return F(); }
template <const auto& F = callable> using CallRef = decltype(F);
template <const auto& F> struct Key {};
template <const auto& F> using ForwardKey = Key<F>;
template <const Callable& F> struct TypedKey {};
template <int& N> int& reference() { return N; }
template <auto& N> int increase() { return ++N; }

static_assert(typed<callable>() == 42);
static_assert(deduced<callable>() == 42);
static_assert(__is_same(CallRef<callable>, const Callable&));
static_assert(__is_same(CallRef<>, const Callable&));
static_assert(__is_same(TypedKey<callable>, TypedKey<(callable)>));
static_assert(__is_same(Key<callable>, Key<alias>));
static_assert(__is_same(Key<callable>, ForwardKey<alias>));
static_assert(!__is_same(Key<callable>, Key<other>));

int main() {
  ycxx_test::Checks<2> checks;
  int& ref = reference<number>();
  checks.check("mutable-reference", &ref == &number && increase<number>() == 10 && ref == 10);
  checks.check("callable-reference", typed<callable>() == deduced<callable>());
  checks.report();
  return checks.passed() ? 0 : 1;
}
