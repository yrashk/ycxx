// N3096 6.5.16. An alias of a const pointer array preserves const slots.
typedef int *Slots[2];
typedef const Slots Fixed;
void clear(void) {
    Fixed entries = {};
    entries[0] = nullptr; //! error
}
