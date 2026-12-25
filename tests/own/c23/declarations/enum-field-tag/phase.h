enum Phase { Before = -2, Running, Done = 3 };
struct Record {
    unsigned char marker;
    enum Phase phase;
    const enum Phase initial;
    volatile enum Phase observed;
    unsigned long stamp;
};
