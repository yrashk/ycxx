#include "args.h"

int parse_year(const char* text) {
  int year = 0;
  for (const char* p = text; *p; ++p) {
    if (*p < '0' || *p > '9' || year > 100000) return 0;
    year = year * 10 + (*p - '0');
  }
  return year;
}
