// N3220 6.3.2.3 and 6.5.17.2. The destination pointer would lose const.
typedef struct Node Entry;
int bad(Entry **link, const Entry *item) {
    *link = item;
    return 0;
}
//! error[ycxx]@4:13
//! error[gcc]@4:11
//! error[clang]@4:11
