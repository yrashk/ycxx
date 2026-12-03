#include <easter.h>
#include <workdays.h>

namespace cal {

namespace {

struct Fixed {
  int month, day;
  Holiday holiday;
};

constexpr Fixed fixed_holidays[] = {
    {.month = 1, .day = 1, .holiday = Holiday::new_year},
    {.month = 5, .day = 1, .holiday = Holiday::labour_day},
    {.month = 12, .day = 25, .holiday = Holiday::christmas},
};

}  // namespace

Holiday holiday(Date d) {
  for (const Fixed& f : fixed_holidays)
    if (f.month == d.month && f.day == d.day) return f.holiday;
  const Date sunday = easter(d.year);
  if (add_days(sunday, -2) == d) return Holiday::good_friday;
  if (add_days(sunday, 1) == d) return Holiday::easter_monday;
  return Holiday::none;
}

bool is_working_day(Date d) {
  const Weekday w = weekday(d);
  return w != Weekday::saturday && w != Weekday::sunday && holiday(d) == Holiday::none;
}

int working_days(int year, int month) {
  int count = 0;
  for (int day = 1; day <= days_in_month(year, month); ++day) count += is_working_day(Date{year, month, day});
  return count;
}

}  // namespace cal
