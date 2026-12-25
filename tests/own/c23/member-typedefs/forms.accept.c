// N3220 6.7.9p3, 6.7.7.2p1 and 6.7.7.3p3. Each declarator starts from the same byte type.
typedef unsigned char Byte;
typedef struct {
    Byte kind;
    Byte prefix[3];
    Byte *payload;
} Packet;
