struct Counters {
    unsigned char *bytes;
    int marker;
    int *words;
};

int post_up(const struct Counters *, int);
int pre_down(struct Counters *, int);
int pre_up(struct Counters *, int);
int post_down(struct Counters *, int);
int advance(struct Counters *, int);
