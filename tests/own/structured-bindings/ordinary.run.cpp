// CHECKS: copy-decomposition copy-independence reference-binding reference-mutation
// CHECKS: forwarding-binding forwarding-mutation list-copy list-copy-independence
// CHECKS: direct-and-list-initialization
#include "../coverage-checks.h"
// #285, spec-only. Copy, direct and direct-list initialization evaluate the source once ([dcl.struct.bind]).
struct Reading {
  int low;
  int high;
};

int loads;

Reading& load(Reading& reading) {
  ++loads;
  return reading;
}

struct ExplicitCopy {
  int value;
  explicit ExplicitCopy(int initial) : value(initial) {}
  explicit ExplicitCopy(const ExplicitCopy& source) : value(source.value + 1) {}
};

int main() {
  Reading reading{17, 29};

  auto [low, high] = load(reading);
  if (!ycxx_test::report_check("copy-decomposition", !(loads != 1 || low != 17 || high != 29)))
    return 1;
  low = 41;
  high = 43;
  if (!ycxx_test::report_check("copy-independence", !(reading.low != 17 || reading.high != 29)))
    return 2;

  auto& [left, right](load(reading));
  if (!ycxx_test::report_check("reference-binding", !(loads != 2 || &left != &reading.low || &right != &reading.high)))
    return 3;
  left = 31;
  reading.high = 47;
  if (!ycxx_test::report_check("reference-mutation", !(reading.low != 31 || right != 47 || low != 41 || high != 43)))
    return 4;

  auto&& [forward_low, forward_high]{load(reading)};
  if (!ycxx_test::report_check("forwarding-binding", !(loads != 3 || &forward_low != &left || &forward_high != &right)))
    return 5;
  forward_high = 53;
  if (!ycxx_test::report_check("forwarding-mutation", !(reading.high != 53)))
    return 6;

  auto [list_low, list_high]{load(reading)};
  if (!ycxx_test::report_check("list-copy", !(loads != 4 || list_low != 31 || list_high != 53)))
    return 7;
  list_high = 59;
  if (!ycxx_test::report_check("list-copy-independence", !(reading.high != 53 || list_high != 59 || loads != 4)))
    return 8;

  ExplicitCopy initial(61);
  auto [direct_value](initial);
  auto [list_value]{initial};
  if (!ycxx_test::report_check("direct-and-list-initialization", !(direct_value != 62 || list_value != 62 || initial.value != 61)))
    return 9;
}
