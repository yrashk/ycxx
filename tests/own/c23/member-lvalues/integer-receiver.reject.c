// N3220 6.5.3.4p4 and 6.5.17.1p2. The receiver makes the member const.
typedef struct Row { unsigned long serial; } Entry;
int change(const Entry *row) {
    row->serial = 3UL;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:17
//! error[clang]@4:17
