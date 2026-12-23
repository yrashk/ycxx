// N3096 6.2.3p1 and 6.6p7-8. A tag and a member leave the ordinary identifier visible.
enum { Limit = 17 };
struct Limit { int Limit; };
static_assert(Limit == 17);
