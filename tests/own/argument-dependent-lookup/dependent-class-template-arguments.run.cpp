// CHECKS: calls-direct pick calls-pick calls-nested calls-defaulted calls-packed
// CHECKS: calls-parenthesized calls-constant
#include "../coverage-checks.h"
// #165, [basic.lookup.argdep], [temp.dep.candidate], [temp.point]
// EXIT: 0
namespace tags {
struct Tag {};
struct Default {};
constexpr int constant_value = 7;
}

namespace wrappers {
template<class T> struct Carrier {};
template<class T, class U = tags::Default> struct DefaultBox {};
template<class Lead, class... Rest> struct Pack {};
template<class T, int Value> struct ConstantBox {};
}

namespace calls {
template<class T> int direct(const wrappers::Carrier<T>& value) {
  return pick(value);
}

template<class T> int nested(const wrappers::Carrier<wrappers::Carrier<T>>& value) {
  return nested_pick(value);
}

template<class T> int defaulted(const wrappers::DefaultBox<T>& value) {
  return default_pick(value);
}

template<class T> int packed(const wrappers::Pack<int, float, T>& value) {
  return pack_pick(value);
}

template<class T> int paren_pick(const T&) { return 5; }

template<class T> int parenthesized(const wrappers::Carrier<T>& value) {
  return (paren_pick)(value);
}

template<class T> int constant_pick(const T&) { return 6; }

template<class T> int constant(const wrappers::ConstantBox<T, tags::constant_value>& value) {
  return constant_pick(value);
}
}

namespace tags {
int pick(const wrappers::Carrier<Tag>&) { return 1; }
int nested_pick(const wrappers::Carrier<wrappers::Carrier<Tag>>&) { return 2; }
int default_pick(const wrappers::DefaultBox<int>&) { return 3; }
int pack_pick(const wrappers::Pack<int, float, Tag>&) { return 4; }
int paren_pick(const wrappers::Carrier<Tag>&) { return 7; }
int constant_pick(const wrappers::ConstantBox<int, constant_value>&) { return 8; }
}

namespace calls {
// Ordinary lookup in the template is fixed before this declaration.
int pick(const wrappers::Carrier<tags::Tag>&) { return 9; }
}

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  using Direct = wrappers::Carrier<tags::Tag>;
  using Nested = wrappers::Carrier<Direct>;
  using Defaulted = wrappers::DefaultBox<int>;
  using Packed = wrappers::Pack<int, float, tags::Tag>;
  using Constant = wrappers::ConstantBox<int, tags::constant_value>;
  Direct value;
  Nested nested;
  Defaulted defaulted;
  Packed packed;
  Constant constant;
  checks.fail_if("calls-direct", (calls::direct(value) != 1) ? true : false);
  checks.fail_if("pick", (pick(value) != 1) ? true : false);
  checks.fail_if("calls-pick", (calls::pick(value) != 9) ? true : false);
  checks.fail_if("calls-nested", (calls::nested(nested) != 2) ? true : false);
  checks.fail_if("calls-defaulted", (calls::defaulted(defaulted) != 3) ? true : false);
  checks.fail_if("calls-packed", (calls::packed(packed) != 4) ? true : false);
  checks.fail_if("calls-parenthesized", (calls::parenthesized(value) != 5) ? true : false);
  checks.fail_if("calls-constant", (calls::constant(constant) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
