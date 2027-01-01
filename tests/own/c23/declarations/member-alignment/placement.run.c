// N3096 6.2.8, 6.7.2.1 and 6.7.5. N3220 6.2.8, 6.7.3.2 and 6.7.6.
// PEER: observer.cpp
// EXIT: 0
struct Row {
    int a;
    alignas(16) int b;
    int c;
};
struct Row sample = {19, 43, 71};
static_assert(alignof(int) == 4);
static_assert(alignof(struct Row) == 16);
static_assert(sizeof(struct Row) == 32);
static_assert(__builtin_offsetof(struct Row, b) == 16);
static_assert(__builtin_offsetof(struct Row, c) == 20);

int read_row(const struct Row *p)
{
    return p->b - p->c;
}

struct Group {
    int tag;
    _Alignas(8) int first, second;
};
struct Group group = {31, 59, 83};
static_assert(alignof(struct Group) == 8);
static_assert(sizeof(struct Group) == 24);
static_assert(__builtin_offsetof(struct Group, first) == 8);
static_assert(__builtin_offsetof(struct Group, second) == 16);

union Slot {
    int plain;
    alignas(16) int strong;
};
static_assert(alignof(union Slot) == 16);
static_assert(sizeof(union Slot) == 16);
static_assert(__builtin_offsetof(union Slot, strong) == 0);
