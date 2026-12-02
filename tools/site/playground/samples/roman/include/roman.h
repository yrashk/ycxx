// Roman numerals, 1 to 3999.
#pragma once

namespace roman {

// Writes `value` as a numeral into `out` (at least 16 characters) and returns `out`, or returns
// nullptr when the value is out of range.
char* format(int value, char* out);

// The value of a numeral, or 0 when it is not a well-formed numeral.
int parse(const char* numeral);

}  // namespace roman
