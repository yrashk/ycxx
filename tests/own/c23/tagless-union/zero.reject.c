// N3220 6.7.7.3p1. A fixed array member needs a positive bound.
typedef union {
    int value;
    unsigned char bytes[0]; //! error
} Overlay;
