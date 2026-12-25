// N3220 6.6p8 and 6.7.3.3p12,15. Evaluate at full width before forming int values.
enum {
    High = (1LL << 32) / 4,
    Low = -((1LL << 32) / 2),
    AfterLow,
    Top = ((1ULL << 33) - 1) >> 2
};
static_assert(High == 1073741824 && Low == -2147483647 - 1);
static_assert(AfterLow == -2147483647 && Top == 2147483647);
