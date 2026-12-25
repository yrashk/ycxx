// [class.mem], [dcl.array] and [dcl.typedef]. The unnamed class has fixed-size array members.
typedef struct {
    unsigned char code[3];
    int count;
    double readings[5];
    long long ticks[2];
} Report;
