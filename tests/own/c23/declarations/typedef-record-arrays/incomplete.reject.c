// N3096 6.7.6.2. The element type is incomplete at the array declaration.
typedef struct Slot Entry;
int bad(void) {
    Entry rows[2] = {};
    return 0;
}
struct Slot { int code; int count; };
//! error[ycxx]@4:11
//! error[gcc]@4:11
//! error[clang]@4:15
