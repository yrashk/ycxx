struct Output {
    int tag;
    unsigned char *bytes;
    int *words;
};

int put(const struct Output *, int, int);
int combine(struct Output *, int, int);
