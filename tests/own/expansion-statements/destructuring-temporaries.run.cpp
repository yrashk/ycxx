// [stmt.expand]: evaluate the initializer once and preserve rvalue member bindings.
// CHECKS: initializer-once temporary-members empty-initializer empty-body
// CHECKS: return-first-member return-second-member return-no-positive continue-to-next-member break-before-next-member
#include "../coverage-checks.h"

struct Record {
  int integer;
  short small;
};

struct Empty {};

int initialized;
Record make_record() {
  ++initialized;
  return {4, 2};
}
Empty make_empty() {
  ++initialized;
  return {};
}

template<class> constexpr bool rvalue = false;
template<class T> constexpr bool rvalue<T&&> = true;

int first_positive(const Record& record) {
  template for (auto member : record) {
    if constexpr (false) template for (auto value : {99}) {
      return value;
    }
    if (member > 0) return member;
  }
  return -1;
}

int until_two(const Record& record) {
  int digits = 0;
  template for (auto member : record) {
    if (member == 4) continue;
    digits = 10 * digits + member;
    if (member == 2) break;
  }
  return digits;
}

int main() {
  ycxx_test::Checks<9> checks;
  int digits = 0;
  template for (auto&& member : make_record()) {
    static_assert(rvalue<decltype(member)>);
    digits = 10 * digits + member;
  }
  checks.fail_if("initializer-once", initialized != 1);
  checks.fail_if("temporary-members", digits != 42);

  // A zero-member expansion still evaluates its initializer.
  const int before_empty = initialized;
  const int before_digits = digits;
  template for (auto&& member : make_empty()) {
    ++digits;
  }
  checks.fail_if("empty-initializer", initialized != before_empty + 1);
  checks.fail_if("empty-body", digits != before_digits);

  checks.fail_if("return-first-member", first_positive({4, 2}) != 4);
  checks.fail_if("return-second-member", first_positive({0, 2}) != 2);
  checks.fail_if("return-no-positive", first_positive({0, 0}) != -1);
  checks.fail_if("continue-to-next-member", until_two({4, 2}) != 2);
  checks.fail_if("break-before-next-member", until_two({2, 3}) != 2);
  checks.report();
  return checks.passed() ? 0 : 1;
}
