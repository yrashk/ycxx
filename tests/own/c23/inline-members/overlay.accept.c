// N3220 6.7.3.2p15-19. The named members keep their inner names out of the outer union.
typedef union {
    union { unsigned char bytes[9]; long long word; } block;
    union { int word; char bytes[3]; } small;
    int word;
} Payload;
