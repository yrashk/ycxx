// N3220 6.2.7 and 6.7.3.4. Compare the outer members without merging their inner tags.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4405 GCC rejects the changed nested tag.
struct Original { int key; unsigned serial; };
struct Revised { const int serial; unsigned key; };
struct Summary { struct Original row; };
struct Summary { struct Revised row; };
static_assert(__builtin_offsetof(struct Summary, row.key) == 0);
