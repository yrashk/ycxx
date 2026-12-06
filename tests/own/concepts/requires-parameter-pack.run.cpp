// CHECKS: b-1 inner
#include "../coverage-checks.h"
// A function parameter pack in a requires-expression's parameter list ([expr.prim.req.general]/2)
// stands for its elements in the requirements' pack expansions ([temp.variadic]/8), with none,
// one or several of them. The shape of libycxx's `__construct_at_ok` (memory_base.hpp, #1788).
inline void* operator new(decltype(sizeof 0), void* p) noexcept { return p; }

template <class T, class... A>
concept constructible_at = requires(void* p, A&&... a) { ::new (p) T(static_cast<A&&>(a)...); };

struct G { int operator()(int, int) const { return 0; } };
template <class T, class... A>
concept callable = requires(T t, A... a) { t(a...); };

template <class... A>
concept foldable = requires(A&&... a) { (0, ..., a); };

template <class... A>
concept counted = requires(A... a) { requires sizeof...(a) == 2; };

template <class T, class... A>
  requires constructible_at<T, A...>
constexpr T* construct_at(T* l, A&&... a) {
  return ::new (static_cast<void*>(l)) T(static_cast<A&&>(a)...);
}

// The requires-expression's pack hides the function's of the same name.
template <class... A>
constexpr bool inner(A... a) {
  return requires(A... a, int b) { G{}(a..., b); } && sizeof...(a) == 1;
}

static_assert(constructible_at<char>);
static_assert(constructible_at<int, int>);
static_assert(!constructible_at<int, int, int>);
static_assert(callable<G, int, int>);
static_assert(!callable<G, int>);
static_assert(foldable<>);
static_assert(foldable<int, long>);
static_assert(counted<int, char>);
static_assert(!counted<int>);

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  char b[2] = {1, 1};
  construct_at(b + 1);
  int i = 0;
  construct_at(&i, 7);
  checks.fail_if("b-1", (b[1] != 0 || i != 7) ? true : false);
  checks.fail_if("inner", (!inner(1) || inner(1, 2)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
