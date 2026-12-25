// [dcl.link]. Define the arrays in a separate translation unit.
static int first = 7;
static int second = 11;

extern "C" {
int *slots[3] = {&first, &second, nullptr};
const int *views[2] = {&first, &second};

int observe() {
    if (second != 17 || slots[2] != &first) return 1;
    first = 29;
    return 0;
}
}
