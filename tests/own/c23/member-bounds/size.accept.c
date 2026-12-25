// N3220 6.5.4.4 and 6.6p8. Both complete integer types have constant sizes.
typedef struct {
    unsigned char bytes[3 * sizeof(int) - sizeof(short)];
    int tail;
} Packet;
