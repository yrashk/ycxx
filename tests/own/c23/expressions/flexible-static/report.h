struct Report {
    int id;
    int count;
    int data[];
};

static_assert(alignof(struct Report) == 4);
static_assert(sizeof(struct Report) == 8);
static_assert(__builtin_offsetof(struct Report, data) == 8);
