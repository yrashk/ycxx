// N3096 6.7.2.1p4-5,11-14. Adjacent fields can share a byte.
struct Octet {
    const unsigned int first:1;
    volatile signed int rest:7;
    char next;
};

// On AMD64 and AAPCS64 the final field fits the first container only in Exact.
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
