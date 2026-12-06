// CHECKS: forward-order-true-value forward-order-false-value reverse-order-true-value
// CHECKS: reverse-order-false-value
#include "../coverage-checks.h"
// [class.conv.fct]/4, [over.match.conv]/1, [expr.static.cast]/5
struct ForwardOrder {
  int code;
  constexpr explicit operator bool() const noexcept { return code == 7; }
};

struct ReverseOrder {
  int code;
  explicit constexpr operator bool() const noexcept { return code == 7; }
};

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks, int argc, char** argv) {
  bool first_is_good = argc <= 1;
  int first_code = first_is_good ? 7 : 9;
  int second_code = first_is_good ? 9 : 7;
  const ForwardOrder forward_first{first_code};
  const ForwardOrder forward_second{second_code};
  const ReverseOrder reverse_first{first_code};
  const ReverseOrder reverse_second{second_code};

  if (checks.fail_if("forward-order-true-value", static_cast<bool>(forward_first) != first_is_good))
    return 1;
  if (checks.fail_if("forward-order-false-value", static_cast<bool>(forward_second) == first_is_good))
    return 2;
  if (checks.fail_if("reverse-order-true-value", static_cast<bool>(reverse_first) != first_is_good))
    return 3;
  if (checks.fail_if("reverse-order-false-value", static_cast<bool>(reverse_second) == first_is_good))
    return 4;
  return 0;
}

int main(int argc, char** argv) {
  Coverage checks;
  const int status = exercise(checks, argc, argv);
  checks.report();
  return status;
}
