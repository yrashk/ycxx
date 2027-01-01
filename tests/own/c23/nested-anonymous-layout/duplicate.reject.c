// N3096 6.2.3 and 6.7.2.1p22. The nested declaration already introduced i.
struct Sample {
    union {
        struct { int i; int j; };
        struct { long k; long l; } w;
    };
    int i;
};
//! error@7:9
