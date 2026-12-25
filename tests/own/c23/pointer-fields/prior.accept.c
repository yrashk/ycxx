// N3096 6.7.2.3p13 and 6.7.6.1p1. The pointer and its target can be qualified separately.
struct Page { int number; };
struct Book {
    const struct Page *cover;
    struct Page *volatile pages[5];
};
