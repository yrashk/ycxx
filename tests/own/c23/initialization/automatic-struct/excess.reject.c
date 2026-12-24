// N3220 6.7.11. The third expression has no corresponding field.
struct Point { int x; int y; };
int check(struct Point *p);
int bad(void) {
    struct Point p = {1, 2, 3}; //! error:29
    return check(&p);
}
