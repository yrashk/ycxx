enum Mark { Free, Taken = 7 };
struct Slot {
    unsigned long guard;
    int delta;
    unsigned int code;
    enum Mark mark;
};
