struct Meter {
    int label;
    int level;
    unsigned char ticks;
    unsigned char guard;
};

int adjust(struct Meter *, int);
int wrap(struct Meter *);
int local_steps(void);
