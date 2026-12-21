// N3096 6.7.2.1p11, 6.7.6.2p1,4 and 6.7.8p3. Each array has its own fixed bound.
typedef struct {
    unsigned char code[3];
    int count;
    double readings[5];
    long long ticks[2];
} Report;
