static_assert((0 ? (1U << 4294967296ULL) : 17) == 17);
static_assert((1 ? 19 : (-2 << 1)) == 19);
static_assert((0 && (1U >> 4294967296ULL)) == 0);
static_assert((1 || (1U << -1)) == 1);
static_assert(sizeof(1U << 4294967296ULL) == sizeof(unsigned int));
static_assert(_Generic(1U << 4294967296ULL, unsigned int: 1, default: 0));
static_assert(_Generic(1, int: 23, default: (1U >> 4294967296ULL)) == 23);
