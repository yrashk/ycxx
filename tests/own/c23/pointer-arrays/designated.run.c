// N3096 6.7.10. The greatest initialized index determines the inferred bound.
int main(void) {
    short a = 3;
    short b = 7;
    short *items[] = {[3] = &b, &a, [1] = &a};
    if (sizeof items != 5 * sizeof(short *)) return 1;
    if (items[0] || items[2] || items[3] != &b) return 2;
    if (items[1] != &a || items[4] != &a) return 3;
    *items[1] = 31;
    return *items[4] != 31;
}
