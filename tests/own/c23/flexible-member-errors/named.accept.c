// N3096 6.7.2.1p3. One preceding named field suffices.
struct Row { int count; int values[]; };
static_assert(sizeof(struct Row) == 4);
