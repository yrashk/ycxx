// N3096 6.4.1 and 6.7.11p1-3. Either spelling permits an omitted message.
static_assert(-3);
_Static_assert(2 + 3 * 4 == 14, "multiplication precedes addition");
static_assert((1u << 5) == 32u, "unsigned shift");
_Static_assert(9 - 2);
