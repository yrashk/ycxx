// N3096 6.2.4 and 6.8.4.2. Assign both elements before any read on direct entry.
static void store(int *p, int n) {
    *p = n;
}

static int fill(int key) {
    int calls = 0;
    switch (key) {
    case 0:
        int row[2] = {++calls, 7};
    default:
        store(&row[0], 3);
        row[1] = 5;
        return 100 * calls + 10 * row[0] + row[1];
    }
}

int main(void) {
    if (fill(0) != 135) return 1;
    return fill(1) != 35;
}
