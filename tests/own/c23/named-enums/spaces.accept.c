// N3096 6.2.3 and 6.7.2.2. The tag, enumerator and field use separate name spaces.
enum Limit { Limit = 17, Last = Limit + 1 };
struct Window { int Limit; };
static_assert(Limit == 17 && Last == 18);
