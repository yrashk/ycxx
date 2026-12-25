// N3096 6.5.2.3p2. The second guard refers to a missing field.
typedef struct Slot { int count; } Slot;
int revise(Slot *slot, int write) {
    if (write == 1) slot->count = 7;
    if (write == 2) {
        slot->missing = 9;
    }
    return 0;
}
//! error[ycxx]@6:15
//! error[gcc]@6:13
//! error[clang]@6:15
