// N3096 6.7.6.2p1. A constant array bound must be positive even in a member declaration.
typedef struct {
    int samples[0]; //! error
} Batch;
