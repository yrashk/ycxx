// The checks. The exit status is the number that failed:
//   ycxx build tests && .ycxx/out/tests; echo "$? failed"
#include <easter.h>
#include <workdays.h>

namespace {

int failed = 0;

void check(bool ok) { failed += ok ? 0 : 1; }

}  // namespace

int main() {
  using namespace cal;
  check(to_days(Date{1970, 1, 1}) == 0);
  check(to_days(Date{2000, 3, 1}) == 11017);
  check(from_days(to_days(Date{1600, 2, 29})) == Date{1600, 2, 29});
  check(from_days(-1) == Date{1969, 12, 31});
  check(weekday(Date{2026, 12, 2}) == Weekday::wednesday);
  check(weekday(Date{2000, 1, 1}) == Weekday::saturday);
  check(add_days(Date{2024, 2, 28}, 1) == Date{2024, 2, 29});
  check(easter(2026) == Date{2026, 4, 5});
  check(easter(2027) == Date{2027, 3, 28});
  check(easter(2038) == Date{2038, 4, 25});
  check(easter(1818) == Date{1818, 3, 22});
  check(holiday(Date{2026, 4, 3}) == Holiday::good_friday);
  check(holiday(Date{2026, 4, 6}) == Holiday::easter_monday);
  check(holiday(Date{2026, 12, 25}) == Holiday::christmas);
  check(!is_working_day(Date{2026, 12, 5}));  // a Saturday
  check(working_days(2026, 4) == 20);         // 22 weekdays, less Good Friday and Easter Monday
  check(working_days(2026, 12) == 22);        // 23 weekdays, less Christmas
  return failed;
}
