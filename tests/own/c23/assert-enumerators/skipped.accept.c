// N3096 6.6p7-8,17 and 6.7.11. Both operands bind, but the divisions are skipped.
enum { Off, On, Scale = 7 };
static_assert(On || Scale / Off);
static_assert(!(Off && Scale / Off));
