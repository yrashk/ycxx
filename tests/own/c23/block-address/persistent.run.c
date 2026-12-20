// N3096 6.2.4 and 6.6. The second call observes the pointer stored by the first.
static int first = 11;
int second = 17;

static int take(void) {
    static int *p = {(&first),};
    int old = *p;
    *p = 29;
    p = &second;
    return old;
}

int main(void) {
    if (take() != 11 || first != 29 || second != 17) return 1;
    if (take() != 17 || second != 29) return 2;
    return take() != 29;
}
