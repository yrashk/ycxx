// N3096 6.5.3.2 and 6.5.16.1. The first store changes the slot, the second its new target.
static void replace(int **q, int *value) {
    *q = value;
    **q = 31;
}

int main(void) {
    int first = 7;
    int second = 11;
    int *p = &first;
    int **q = &p;
    if (*q != &first || **q != 7) return 1;
    replace(q, &second);
    if (p != &second || second != 31 || first != 7) return 2;
    **q += 4;
    return second != 35;
}
