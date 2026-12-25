typedef union {
    unsigned char prefix[9];
    unsigned long long sequence;
} DuplicatePayload;

typedef union {
    unsigned char prefix[9];
    unsigned long long sequence;
} DuplicatePayload; //! error@+0:3
