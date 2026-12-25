// N3096 6.7.6.1p1 and 6.7.6.2p1,3. Each array element is a complete pointer type.
typedef struct {
    void *contexts[1];
    const char *names[3];
    volatile int *const slots[2];
    double *volatile samples[4];
} Table;
