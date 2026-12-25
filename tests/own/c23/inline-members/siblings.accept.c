// N3220 6.7.3.4p9 and 6.2.3p1. Each named field has its own tagless structure type.
typedef struct {
    struct { int value; } first;
    struct { int value; } second;
    char value;
} Pair;
