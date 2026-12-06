// CHECKS: h-result get take has g-result dependent first-gettable v-result
#include "../coverage-checks.h"
// An unqualified name that ordinary lookup finds nothing or only functions for is a template-name
// before `<`, so argument-dependent lookup finds the function template of `h<int>(n::S{})`
// ([temp.names]/3, P0846R0, [basic.lookup.argdep]/1) (#1766).
namespace n {
struct S {};
template <class T> int h(S) { return 1; }
template <int I> int get(S) { return I; }
template <class T> struct box {};
template <class T> int take(box<T>) { return 3; }
// A hidden friend template, found only through its class ([basic.lookup.argdep]/4).
struct Locale {
  template <class F> friend int has(const Locale&) { return 5; }
};
}  // namespace n

// Ordinary lookup finds a non-template function: the template-id still names what argument-
// dependent lookup adds, and the non-template is not a candidate ([temp.arg.explicit]).
int g(int) { return 100; }
namespace n {
template <class T> int g(S) { return 7; }
}

// Ordinary lookup finds a variable: `<` is less-than.
int v = 1;

// A dependent call, resolved at instantiation ([temp.dep.candidate]).
template <class T> int dependent(T t) { return h<int>(t) + get<2>(t); }

// A pair-like concept in the manner of std::ranges' subrange constraints.
template <class T>
concept first_gettable = requires(T t) { get<0>(t); };

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("h-result", (h<int>(n::S{}) != 1) ? true : false);
  checks.fail_if("get", (get<4>(n::S{}) != 4) ? true : false);
  checks.fail_if("take", (take<int>(n::box<int>{}) != 3) ? true : false);
  checks.fail_if("has", (has<char>(n::Locale{}) != 5) ? true : false);
  checks.fail_if("g-result", (g<long>(n::S{}) != 7) ? true : false);
  checks.fail_if("dependent", (dependent(n::S{}) != 3) ? true : false);
  checks.fail_if("first-gettable", (!first_gettable<n::S> || first_gettable<int>) ? true : false);
  int w = 2;
  checks.fail_if("v-result", (!(v < 2) || !(v < w)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
