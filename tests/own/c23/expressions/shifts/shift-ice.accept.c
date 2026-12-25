static_assert(_Generic(true << 3ULL, int: 1, default: 0));
static_assert(_Generic(1U << 3ULL, unsigned int: 1, default: 0));
static_assert(_Generic(1L >> 1U, long: 1, default: 0));
static_assert(_Generic(0x8000000000000000ULL >> 63LL, unsigned long long: 1, default: 0));

static_assert((true << 3ULL) == 8);
static_assert((0x8000000000000000ULL >> 63LL) == 1ULL);
static_assert((1U << 31LL) == 0x80000000U);
static_assert((0x80000000U << 1ULL) == 0U);
static_assert((3 + 4 << 1 + 1) == 28);
static_assert((15 >> 2 >> 1) == 1);
static_assert((1 << 4 < 17) == 1);
static_assert((-9 >> 3ULL) == -2);
