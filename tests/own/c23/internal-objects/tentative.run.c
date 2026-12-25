// N3096 §§6.2.2p3–4, 6.2.4p3, 6.9.2p2. One zero-initialized object.
static int count;

int *address(void) {
    return &count;
}

static int count;
extern int count;

int advance(void) {
    count = count + 1;
    return count;
}

int main(void) {
    int *saved = address();
    if (*saved != 0) return 1;
    if (advance() != 1) return 2;
    if (advance() != 2) return 3;
    if (saved != &count || *saved != 2) return 4;
    *saved = 10;
    if (advance() != 11) return 5;
    return 0;
}
