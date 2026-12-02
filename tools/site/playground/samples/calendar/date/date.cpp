#include <date.h>

namespace cal {

// Counts in 400-year eras, which repeat exactly: 146097 days each. Years start in March, so the
// leap day is the last day of the year.
int to_days(Date d) {
  const int y = d.month <= 2 ? d.year - 1 : d.year;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const int year_of_era = y - era * 400;                                  // 0 to 399
  const int month_from_march = d.month > 2 ? d.month - 3 : d.month + 9;  // 0 to 11
  const int day_of_year = (153 * month_from_march + 2) / 5 + d.day - 1;   // 0 to 365
  const int day_of_era = year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
  return era * 146097 + day_of_era - 719468;
}

Date from_days(int days) {
  const int z = days + 719468;
  const int era = (z >= 0 ? z : z - 146096) / 146097;
  const int day_of_era = z - era * 146097;
  const int year_of_era = (day_of_era - day_of_era / 1460 + day_of_era / 36524 - day_of_era / 146096) / 365;
  const int day_of_year = day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
  const int month_from_march = (5 * day_of_year + 2) / 153;
  const int day = day_of_year - (153 * month_from_march + 2) / 5 + 1;
  const int month = month_from_march < 10 ? month_from_march + 3 : month_from_march - 9;
  return Date{year_of_era + era * 400 + (month <= 2 ? 1 : 0), month, day};
}

Weekday weekday(Date d) {
  const int days = to_days(d);  // 1970-01-01 was a Thursday
  const int from_monday = ((days % 7) + 7 + 3) % 7;
  return static_cast<Weekday>(from_monday);
}

Date add_days(Date d, int days) { return from_days(to_days(d) + days); }

}  // namespace cal
