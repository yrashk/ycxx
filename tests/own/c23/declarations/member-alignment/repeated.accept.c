// N3096 6.2.7 and 6.7.2.3. Both declarations specify the same member alignment.
struct Entry { int index; alignas(8) int value; };
struct Entry { int index; alignas(8) int value; };
static_assert(alignof(struct Entry) == 8);
static_assert(__builtin_offsetof(struct Entry, value) == 8);
struct Entry repeated_entry = {5, 37};
