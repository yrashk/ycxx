// N3096 6.5.2.1. One array fixes the slots, the other protects the targets.
int main(void) {
    int a = 7;
    int b = 11;
    int *const fixed[2] = {&a, &b};
    const int *views[2] = {&a, &b};
    *fixed[1] = 29;
    views[0] = &b;
    return *views[0] != 29 || *views[1] != 29 || a != 7;
}
