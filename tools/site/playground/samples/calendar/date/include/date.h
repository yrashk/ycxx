// Dates on the proleptic Gregorian calendar, as days since 1970-01-01.
#pragma once

namespace cal {

struct Date {
  int year;
  int month;  // 1 to 12
  int day;    // 1 to 31

  constexpr bool operator==(const Date&) const = default;
};

enum class Weekday : unsigned char { monday, tuesday, wednesday, thursday, friday, saturday, sunday };

constexpr bool is_leap(int year) { return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0); }

constexpr int days_in_month(int year, int month) {
  constexpr int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month == 2 && is_leap(year) ? 29 : lengths[month - 1];
}

static_assert(days_in_month(2024, 2) == 29 && days_in_month(1900, 2) == 28);

constexpr bool valid(Date d) {
  return d.month >= 1 && d.month <= 12 && d.day >= 1 && d.day <= days_in_month(d.year, d.month);
}

// Days since 1970-01-01 (negative before), and back.
int to_days(Date d);
Date from_days(int days);

Weekday weekday(Date d);
Date add_days(Date d, int days);

}  // namespace cal
