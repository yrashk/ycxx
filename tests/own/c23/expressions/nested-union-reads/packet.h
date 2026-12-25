struct Span {
    unsigned long guard;
    int base;
    int delta;
};
union Data {
    int delta;
    struct Span span;
};
struct Packet {
    int delta;
    union Data data;
    int end;
};
