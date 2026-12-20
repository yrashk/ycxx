// N3096 6.5.16. The slot itself is const.
static int cell;
static int *const slots[1] = {&cell};

void clear(void) {
    slots[0] = nullptr; //! error
}
