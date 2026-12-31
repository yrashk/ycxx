typedef int (*Transform)(int);
struct Slot {
    int marker;
    Transform action;
    Transform spare;
};

int replacement(int);
int clear_zero(struct Slot *);
int clear_nullptr(struct Slot *);
int reinstall(struct Slot *, int);
