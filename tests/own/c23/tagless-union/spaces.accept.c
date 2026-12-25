// N3220 6.2.3p1. Each union has its own member name space.
typedef int Code;
typedef union {
    int Code;
    double value;
} Result;
typedef union {
    unsigned char Code;
    short value;
} Status;
