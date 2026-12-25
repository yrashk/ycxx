// [class.union] and [class.mem]. The two aggregate types have the same member declarations.
typedef union {
    unsigned char bytes[9];
    unsigned long long word;
} Overlay;
typedef struct {
    unsigned char bytes[9];
    unsigned long long word;
} Sequence;
