typedef int (*Handler)(int);
struct Route {
    int tag;
    Handler handler;
};

void missing_handler(void);
int fallback(int);
int available(struct Route *);
void check_handler(struct Route *);
int dispatch(struct Route *, int);
