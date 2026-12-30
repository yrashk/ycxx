// N3096 6.5.16.1. Row decay preserves volatile on the element.
struct Page { unsigned int active; volatile int cells[2][5]; };
int bad(struct Page *page) {
    int *p;
    p = page->cells[page->active];
    return 0;
}
//! error[ycxx]@5:15
//! error[gcc]@5:7
//! error[clang]@5:7
