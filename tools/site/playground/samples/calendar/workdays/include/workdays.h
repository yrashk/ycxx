// Working days: Monday to Friday, except the holidays.
#pragma once
#include <date.h>

namespace cal {

enum class Holiday : unsigned char { none, new_year, good_friday, easter_monday, labour_day, christmas };

// The holiday on `d`, if any: fixed dates, and the ones that move with Easter.
Holiday holiday(Date d);

bool is_working_day(Date d);

// Working days in a month.
int working_days(int year, int month);

}  // namespace cal
