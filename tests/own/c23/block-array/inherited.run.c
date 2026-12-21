// N3096 6.2.2 and 6.2.7. The block inherits internal linkage and a complete type.
static int values[3] = {2, 3, 5};

static int change(void) {
    extern int values[];
    if (sizeof values != 3 * sizeof(int)) return 1;
    values[1] += values[2];
    return 0;
}

int main(void) {
    if (change()) return 1;
    return values[1] != 8;
}
