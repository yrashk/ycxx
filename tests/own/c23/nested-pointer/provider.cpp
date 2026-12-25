// [dcl.link]. Supply a real two-element array for the C function.
extern "C" int change(int **slots);

extern "C" int exercise() {
    int first = 7;
    int second = 11;
    int *slots[2] = {&first, &second};
    if (change(slots)) return 1;
    if (first != 7 || second != 31) return 2;
    return slots[0] != &first || slots[1] != &first;
}
