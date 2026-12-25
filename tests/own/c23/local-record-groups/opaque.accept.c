// N3096 6.7.2.3 and 6.7.6.1. Neither pointer requires a complete target.
struct Page;
struct Lane;
int reserve(int n) {
    n = 7;
    struct Lane *p, *q;
    const struct Page *first, *const last;
    return n;
}
