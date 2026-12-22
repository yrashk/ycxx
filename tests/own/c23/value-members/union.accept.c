// N3220 6.7.3.2p16-19. The complete union occupies one member of the structure.
typedef union { unsigned char bytes[9]; unsigned long long word; } Payload;
struct Message {
    char kind;
    Payload data;
    int count;
};
