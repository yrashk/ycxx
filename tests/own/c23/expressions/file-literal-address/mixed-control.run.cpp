// [basic.stc.static] and [expr.unary.op]. Give each persistent integer its own name.
// PEER: observer.cpp
// EXIT: 0
static int a = 17;
static int b = 17;
static int c = 0;
static int d = -23;
static int e = 29;

extern "C" {
int *first = &a;
int *second = &b;
int *cleared = &c;
int *trailing = &d;
const int *view = &e;
}
