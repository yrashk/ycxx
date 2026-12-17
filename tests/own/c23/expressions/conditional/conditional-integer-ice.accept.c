static_assert((1 ? 31 : 1 / 0) == 31);
static_assert((0 ? 1 / 0 : 19) == 19);
static_assert((1 ? -1 : 1U) > 0);
static_assert((0x100000000ULL ? 3 : 0) == 3);

static_assert(_Generic(0 ? 7 : 3U, unsigned int: 1 ? 8 : 9, default: 0) == 8);
