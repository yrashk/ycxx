// [dcl.typedef], [dcl.array] and [dcl.ptr]. All three declarations use the same alias.
typedef unsigned char Byte;
typedef struct {
    Byte kind;
    Byte prefix[3];
    Byte *payload;
} Packet;
