struct Meter;
typedef int (*Handler)(struct Meter *, int);
struct Meter {
    Handler step;
    int total;
    unsigned int runs;
};
int idle(struct Meter *m, int input);
int inspect(struct Meter *m, int mode);
int active_case(void);
int null_case(void);
int empty_case(void);
