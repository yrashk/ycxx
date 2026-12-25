// N3096 6.7.2 and 6.7.2.1. Each member has its own builtin type specifiers.
typedef struct {
    bool present;
    char initial;
    signed char delta;
    unsigned char code;
    short low;
    unsigned short high;
    int count;
    unsigned int mask;
    long offset;
    unsigned long capacity;
    long long total;
    unsigned long long limit;
    float estimate;
    double average;
    long double precision;
} Measurements;
