struct Record;
typedef void (*Proc)(void *, void *);

struct Subscription {
    int tag;
    Proc cb;
    void *ctx;
    struct Record *record;
};

void release(Proc, void *, struct Record *);
void release_member(struct Subscription *);
