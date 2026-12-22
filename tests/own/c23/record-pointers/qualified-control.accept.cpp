// [class.mem] and [dcl.ptr]. A pointer and its pointee can be qualified independently.
typedef struct {
    const int *source;
    int *const destination;
    volatile unsigned int *const status;
    const void *volatile token;
} Channels;
