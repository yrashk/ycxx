#include <easter.h>

namespace cal {

// The anonymous Gregorian computus: the Paschal full moon from the 19-year lunar cycle, with
// the century corrections for the solar and lunar years, then the Sunday after it.
Date easter(int year) {
  const int golden = year % 19;
  const int century = year / 100, in_century = year % 100;
  const int leap_skips = century / 4, century_rest = century % 4;
  const int moon_correction = (century + 8) / 25;
  const int moon_shift = (century - moon_correction + 1) / 3;
  const int epact = (19 * golden + century - leap_skips - moon_shift + 15) % 30;
  const int leap_rest = in_century / 4, year_rest = in_century % 4;
  const int to_sunday = (32 + 2 * century_rest + 2 * leap_rest - epact - year_rest) % 7;
  const int skip = (golden + 11 * epact + 22 * to_sunday) / 451;
  const int month = (epact + to_sunday - 7 * skip + 114) / 31;
  const int day = (epact + to_sunday - 7 * skip + 114) % 31 + 1;
  return Date{year, month, day};
}

}  // namespace cal
