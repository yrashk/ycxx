// N3220 6.7.3.2, 6.7.3.4, 6.7.4.1 and 6.7.9. The widest variant and the strictest alignment differ.
union Payload {
    unsigned char bytes[9];
    unsigned long word;
};
typedef union Payload Data;
struct Packet {
    int code;
    const union Payload original;
    volatile Data current;
    int end;
};
