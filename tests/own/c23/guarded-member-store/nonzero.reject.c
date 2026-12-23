// N3096 6.3.2.3p3 and 6.5.16.1p1. A nonzero integer cannot supply a null pointer.
typedef struct Slot { char *text; } Slot;
int revise(Slot *slot, int write) {
    if (write != 0) {
        slot->text = 3;
    }
    return 0;
}
//! error[ycxx]@5:22
//! error[gcc]@5:20
//! error[clang]@5:20
