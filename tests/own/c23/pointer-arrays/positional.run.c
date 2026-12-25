// N3096 6.3.2.1 and 6.5.6. The distance between slots is measured in pointers.
int main(void) {
    int a = 7;
    int b = 11;
    int *slots[] = {&a, &b, nullptr};
    int **start = slots;
    int **end = slots + 3;
    if (sizeof slots != 3 * sizeof(int *) || end - start != 3) return 1;
    if (*start != &a || *(start + 1) != &b || slots[2]) return 2;
    slots[2] = slots[0];
    *slots[2] = 19;
    return a != 19 || *slots[1] != 11;
}
