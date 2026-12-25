// N3096 6.2.5, 6.6p4 and 6.7.11. Unsigned arithmetic produces a representable result.
static_assert(~0u + 1u == 0u);
static_assert(0u - 1u > 0u);
