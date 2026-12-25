// N3096 6.7.2p7 and 6.7.2.1p4-5,11. The first field has implementation-defined signedness.
struct Bits {
    int plain:24;
    signed int s:24;
    unsigned int u:24;
};

// N3096 6.7.2.1p4. The limit includes the sign bit of a signed base.
struct FullWidth {
    signed int s:32;
    unsigned int u:32;
};
