// N3220 6.2.7 and 6.5.17.2. Equal layouts do not make distinct tags compatible.
struct Node { int id; };
struct Other { int id; };
int bad(struct Node **link, struct Other *item) {
    *link = item;
    return 0;
}
//! error[ycxx]@5:13
//! error[gcc]@5:11
//! error[clang]@5:11
