// CHECKS: no left-v steps-2 steps-3 r-value
#include "../coverage-checks.h"
// [conv.general]/4, [over.match.conv]/1.1, [class.conv.fct]/4: each contextual conversion to
// bool is a direct-initialization, so an explicit conversion function to bool is a candidate.
struct Flag {
  int v;
  constexpr explicit operator bool() const noexcept { return v != 0; }
};

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks, int argc, char**) {
  const Flag yes{argc}, no{argc - 1};
  int r = 0;
  if (yes) r += 1;
  checks.fail_if("no", (no) ? true : false);
  if (!no) r += 2;
  r += yes ? 4 : 100;
  if (yes && !no) r += 8;
  if (no || yes) r += 16;
  int n = 3;
  Flag left{n};
  while (left) left.v -= 1;
  checks.fail_if("left-v", (left.v != 0) ? true : false);
  int steps = 0;
  for (Flag f{2}; f; f.v -= 1) ++steps;
  checks.fail_if("steps-2", (steps != 2) ? true : false);
  do ++steps; while (Flag{0});
  checks.fail_if("steps-3", (steps != 3) ? true : false);
  const int final_status = r == 31 ? 0 : 10 + r;
  checks.check("r-value", final_status == 0);
  return final_status;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
