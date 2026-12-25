// N3096 6.6p17 and 6.7.11. The unselected divisions are never evaluated.
static_assert(1 || 3 / 0);
static_assert(!(0 && 5 / 0));
static_assert((1 ? 13 : 7 / 0) == 13);
static_assert((0 ? 9 / 0 : 17) == 17, "select the right operand");
