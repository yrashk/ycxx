struct Dispatch {
    int marker;
    int (*const selected)(int, int);
    int (*alternate)(int, int);
};
int invoke(const struct Dispatch *, int, int);
