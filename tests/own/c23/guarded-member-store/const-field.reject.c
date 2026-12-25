// N3096 6.5.16p2 and 6.8.4.1. The guarded assignment requires a modifiable lvalue.
typedef struct Slot { const int seal; } Slot;
int revise(Slot *slot, int write) {
    if (write != 0)
        slot->seal = 7;
    return 0;
}
//! error[ycxx]@5:15
//! error[gcc]@5:20
//! error[clang]@5:20
