// ycxx build links freestanding programs: no C library, so the answer is the exit status.
//   .ycxx/out/app         Easter 2026, counted in days from the last of February: 36 is April 5
//   .ycxx/out/app 2027    Easter in another year: 28 is March 28
#include <easter.h>

#include "args.h"

int main(int argc, char** argv) {
  const int year = argc > 1 ? parse_year(argv[1]) : 2026;
  if (year <= 0) return 255;
  const cal::Date sunday = cal::easter(year);
  return sunday.month == 4 ? 31 + sunday.day : sunday.day;
}
