// XFAIL: ycxx does not yet accept cv-qualified C++ bit-fields (#307).
// [class.bit], [expr.sizeof] and [expr.alignof]. AMD64 and AAPCS64 layout.
struct Octet {
    const unsigned int first:1;
    volatile signed int rest:7;
    char next;
};
struct Exact {
    unsigned int head:31;
    int last:1;
    char next;
};
struct Spill {
    unsigned int head:31;
    int last:2;
    char next;
};
static_assert(alignof(Octet) == 4 && sizeof(Octet) == 4);
static_assert(__builtin_offsetof(Octet, next) == 1);
static_assert(__builtin_offsetof(Exact, next) == 4);
static_assert(__builtin_offsetof(Spill, next) == 5);
