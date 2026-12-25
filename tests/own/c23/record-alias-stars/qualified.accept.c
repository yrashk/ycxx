// N3096 6.7.2.1 and 6.7.6.1. Pointer qualification belongs to each individual declarator.
typedef struct Item Item;
typedef const Item ReadOnly;
struct Range {
    ReadOnly *const first;
    ReadOnly *volatile last;
};
