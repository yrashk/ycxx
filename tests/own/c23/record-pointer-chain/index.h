struct Segment;
struct Index {
    unsigned char code;
    struct Segment *entry;
    const struct Segment *volatile *const head;
    volatile struct Segment *const *volatile *const tail;
    unsigned char end;
};
