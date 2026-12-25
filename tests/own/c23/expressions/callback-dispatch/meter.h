struct Meter;
typedef int (*Handler)(struct Meter *, int);
struct Meter {
    int guard;
    Handler step;
    int total;
};
int add(struct Meter *m, int input);
int subtract(struct Meter *m, int input);
int replay(void);
int forward(struct Meter *p);
