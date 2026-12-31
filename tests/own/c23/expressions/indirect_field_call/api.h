typedef int (*Handler)(int);

struct Route {
    int tag;
    Handler handler;
    int guard;
};

int invoke(struct Route *, int);
int guarded(struct Route *, int);
