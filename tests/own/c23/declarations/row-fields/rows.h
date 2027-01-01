struct Grid {
    int count;
    int (*row)[3];
    int (*const fixed)[3];
    int (*volatile current)[3];
    const int (*input)[3];
    volatile int (*output)[3];
    int tail;
};

static_assert(alignof(struct Grid) == 8);
static_assert(sizeof(struct Grid) == 56);
static_assert(__builtin_offsetof(struct Grid, row) == 8);
static_assert(__builtin_offsetof(struct Grid, fixed) == 16);
static_assert(__builtin_offsetof(struct Grid, current) == 24);
static_assert(__builtin_offsetof(struct Grid, input) == 32);
static_assert(__builtin_offsetof(struct Grid, output) == 40);
static_assert(__builtin_offsetof(struct Grid, tail) == 48);

int local_size(void)
{
    struct Window {
        int (*row)[3];
        const volatile int (*const volatile origin)[3];
        int end;
    };
    return sizeof(struct Window);
}

int main(void)
{
    return local_size() - 24;
}
