// [expr.const], [dcl.init.aggr]: integral array fields of stored namespace-scope constexpr
// records, read directly and through a reference (#1429, from the test of #1537).
struct Entry { unsigned long long limbs[3]; int value; };

inline constexpr Entry entry{{5ULL, 0xfedcba9876543210ULL, 17ULL}, 23};
consteval unsigned long long selected_limb() {
  const Entry& selected = entry;
  return selected.limbs[1];
}
static_assert(selected_limb() == 0xfedcba9876543210ULL);
static_assert(entry.value == 23);

inline constexpr Entry table[] = {{{1, 2, 3}, 7}, {{4, 5, 6}, 11}};
consteval int value() { const Entry& e = table[1]; return e.value; }
static_assert(value() == 11);
consteval unsigned long long limb() { return table[1].limbs[2]; }
static_assert(limb() == 6);
