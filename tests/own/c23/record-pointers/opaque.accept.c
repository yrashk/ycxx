// N3220 6.2.5p24-25 and 6.7.3.2p11. A pointer to void is complete.
typedef struct {
    void *context;
} Handle;
