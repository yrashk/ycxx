// N3220 6.7.3.1p2 and 6.7.4.1. Qualifiers can surround the typedef name.
typedef unsigned int Word;
struct Registers {
    const Word volatile flags;
    Word const limits[2];
    volatile Word *const port;
};
