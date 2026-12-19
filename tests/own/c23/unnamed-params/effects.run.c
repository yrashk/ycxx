// N3096 6.5.2.2 and 6.9.1p10-11. Each argument changes a separate object.
static int bump(int *p) {
    *p += 1;
    return *p;
}

static int *mark(int *p) {
    *p += 2;
    return p;
}

static int check(int, int *a, int *, int *b) {
    return *a != 8 || *b != 19;
}

int main(void) {
    int a = 7;
    int b = 17;
    if (check(bump(&a), &a, mark(&b), &b)) return 1;
    return a != 8 || b != 19;
}
