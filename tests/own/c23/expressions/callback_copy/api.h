typedef int (*Operation)(int);

struct Source {
    int (*target)(const int value);
    int serial;
};

struct Receiver {
    int marker;
    Operation backup;
    Operation target;
};

void copy_from(struct Receiver *dst, const struct Source *src);
void copy_slot(struct Receiver *dst, const struct Receiver *src);
int invoke(struct Receiver *p, int n);
