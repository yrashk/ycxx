// N3096 6.5.2.2p1. The callback result must be complete at the call.
struct Future;
typedef struct Future (*Factory)(int);
int bad(Factory make, int n) {
    make(n);
    return 0;
}
struct Future { int x; int y; };
//! error@5:5
