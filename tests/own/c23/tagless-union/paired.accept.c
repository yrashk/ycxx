// N3220 6.7.3.2p16-19. Only the union members share storage at the start.
typedef union {
    unsigned char bytes[9];
    unsigned long long word;
} Overlay;
typedef struct {
    unsigned char bytes[9];
    unsigned long long word;
} Sequence;
