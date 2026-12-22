// N3096 6.7.2.3p4-5 and N3220 6.7.3.4p4-5. The definition completes the earlier tag.
struct Packet;
typedef struct Packet {
    unsigned char header[4];
    void *payload;
} Message;
struct Entry { struct Packet packet; };
