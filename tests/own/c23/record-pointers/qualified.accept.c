// N3220 6.7.4.1 and 6.7.7.2p1. Qualifiers after the star apply to the pointer.
typedef struct {
    const int *source;
    int *const destination;
    volatile unsigned int *const status;
    const void *volatile token;
} Channels;
