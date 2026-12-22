// N3220 6.7.3.2p16-19 and 6.7.3.4p5. The complete element includes its trailing padding.
struct Event { int id; char flag; };
struct Ring {
    char head;
    struct Event slots[3];
    int tail;
};
