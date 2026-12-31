// N3220 6.2.3 and 6.7.1. Each child has its own member name space.
struct Segment {
    struct { int code; } first;
    union {
        int code;
        unsigned char code; //! error:23
    } last;
};
