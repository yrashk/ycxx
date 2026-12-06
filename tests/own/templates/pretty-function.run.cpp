// CHECKS: namespace-qualified-type alias-canonicalization unsigned-spelling const-spelling
// CHECKS: pointer-cv-spelling reference-category array-extent array-alias function-parameter-type
// CHECKS: nested-template-arguments argument-order canonical-ordered-arguments
#include "../coverage-checks.h"
// #1361: template argument spellings are canonical, ordered and readable after return.
// EXIT: 0
template<class T>
const char* spelling() {
  return __PRETTY_FUNCTION__;
}

template<class First, class Second>
const char* sequence() {
  return __PRETTY_FUNCTION__;
}

bool same_text(const char* first, const char* second) {
  for (; *first == *second; ++first, ++second) {
    if (*first == '\0') return true;
  }
  return false;
}

namespace left { struct Item {}; }
namespace right { struct Item {}; }
using Alias = left::Item;
using FixedArray = int[2];
using IntFunction = void (*)(int);
using LongFunction = void (*)(long);
template<class T> struct Box {};

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  const char* first = spelling<left::Item>();
  const char* second = spelling<right::Item>();
  const char* again = spelling<Alias>();
  checks.fail_if("namespace-qualified-type", (*first == '\0' || *second == '\0' || same_text(first, second)) ? true : false);
  checks.fail_if("alias-canonicalization", (!same_text(first, again)) ? true : false);

  checks.fail_if("unsigned-spelling", (same_text(spelling<int>(), spelling<unsigned int>())) ? true : false);
  checks.fail_if("const-spelling", (same_text(spelling<int>(), spelling<const int>())) ? true : false);
  checks.fail_if("pointer-cv-spelling", (same_text(spelling<const int*>(), spelling<int* const>())) ? true : false);
  checks.fail_if("reference-category", (same_text(spelling<int&>(), spelling<int&&>())) ? true : false);
  checks.fail_if("array-extent", (same_text(spelling<FixedArray>(), spelling<int[3]>())) ? true : false);
  checks.fail_if("array-alias", (!same_text(spelling<FixedArray>(), spelling<int[2]>())) ? true : false);
  checks.fail_if("function-parameter-type", (same_text(spelling<IntFunction>(), spelling<LongFunction>())) ? true : false);
  checks.fail_if("nested-template-arguments", (same_text(spelling<Box<left::Item>>(), spelling<Box<right::Item>>())) ? true : false);

  const char* forward = sequence<left::Item, long>();
  const char* reverse = sequence<long, left::Item>();
  checks.fail_if("argument-order", (same_text(forward, reverse)) ? true : false);
  checks.fail_if("canonical-ordered-arguments", (!same_text(forward, sequence<Alias, long>())) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
