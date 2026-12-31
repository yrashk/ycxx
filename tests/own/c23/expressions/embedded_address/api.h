struct Dial { int label; int setting; };
struct Console {
    int before;
    struct Dial left;
    struct Dial right;
    int after;
};

void turn(struct Dial *, int);
void reset(void *);
int inspect(const struct Dial *, const void *);
void change(struct Console *, int);
int check(const struct Console *);
