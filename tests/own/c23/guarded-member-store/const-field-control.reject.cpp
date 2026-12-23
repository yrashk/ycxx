// [stmt.if] and [expr.assign]. The const field cannot be assigned to.
typedef struct Slot { const int seal; } Slot;
int revise(Slot *slot, int write) {
    if (write != 0)
        slot->seal = 7; //! error
    return 0;
}
