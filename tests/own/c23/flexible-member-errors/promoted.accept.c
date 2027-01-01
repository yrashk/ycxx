// N3096 6.7.2.1p29 example 4. The promoted i counts as a named member.
struct s {
    struct { int i; };
    int a[];
};
static_assert(__builtin_offsetof(struct s, i) == 0);
static_assert(__builtin_offsetof(struct s, a) == 4);
static_assert(sizeof(struct s) == 4);
