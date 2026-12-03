#include <roman.h>

namespace roman {
namespace {

struct Digit {
  int value;
  const char* letters;
};

constexpr Digit digits[] = {
    {1000, "M"}, {900, "CM"}, {500, "D"}, {400, "CD"}, {100, "C"}, {90, "XC"},
    {50, "L"},   {40, "XL"},  {10, "X"},  {9, "IX"},   {5, "V"},   {4, "IV"}, {1, "I"},
};

constexpr int letter_value(char c) {
  switch (c) {
    case 'I': return 1;
    case 'V': return 5;
    case 'X': return 10;
    case 'L': return 50;
    case 'C': return 100;
    case 'D': return 500;
    case 'M': return 1000;
    default: return 0;
  }
}

static_assert(letter_value('X') == 10 && letter_value('?') == 0);

constexpr bool same(const char* a, const char* b) {
  while (*a && *a == *b) ++a, ++b;
  return *a == *b;
}

}  // namespace

char* format(int value, char* out) {
  if (value < 1 || value > 3999) return nullptr;
  char* p = out;
  for (const Digit& d : digits) {
    for (; value >= d.value; value -= d.value)
      for (const char* l = d.letters; *l; ++l) *p++ = *l;
  }
  *p = '\0';
  return out;
}

int parse(const char* numeral) {
  int total = 0;
  for (const char* p = numeral; *p; ++p) {
    const int v = letter_value(p[0]), next = letter_value(p[1]);
    if (v == 0) return 0;
    total += v < next ? -v : v;
  }
  // Only the canonical spelling counts: IIII and IC are not numerals.
  char again[16];
  return total >= 1 && total <= 3999 && same(format(total, again), numeral) ? total : 0;
}

}  // namespace roman
