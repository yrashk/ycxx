// [expr.assign]. A const pointer element cannot be replaced.
static int cell;
static int *const slots[1] = {&cell};

void change() {
    slots[0] = nullptr; //! error
}
