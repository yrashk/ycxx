// N3096 6.2.2 and 6.2.4. Identical local names designate independent objects.
static int *first(void) {
    static int cell = 17;
    static int *p = &cell;
    return p;
}

static int *second(void) {
    static int cell = 17;
    static int *p = &cell;
    return p;
}

int main(void) {
    int *a = first();
    int *b = second();
    if (a == b || *a != 17 || *b != 17) return 1;
    *a = 23;
    return *first() != 23 || *second() != 17;
}
