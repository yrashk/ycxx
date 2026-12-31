// N3220 6.7.3.2, 6.7.3.4 and 6.7.9. Both outer names use the same padded layout.
typedef struct Archive {
    unsigned char prefix;
    struct { int serial; int count; } index;
    union { int count; unsigned char bytes[5]; } payload;
} Catalog;

static_assert(sizeof(struct Archive) == 20);
static_assert(sizeof(Catalog) == sizeof(struct Archive));
