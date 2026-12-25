// N3220 6.7.3.2p11 and 6.7.7.2p1. Each pointer member has its own referenced type.
typedef struct {
    unsigned char *bytes;
    int count;
    double *values;
} Buffer;
