// N3096 6.3.2.1p2 and 6.5.3.2p3. Parentheses retain the object designation.
static void replace(int *p) {
    p[0] = 29;
}

static int check(int value) {
    int local = 6;
    int *p = &((local));
    replace(p);
    if (local != 29)
        return 1;
    if (value != 12)
        return 2;
    replace(&(value));
    if (value != 29)
        return 3;
    return 0;
}

int main(void) {
    return check(12);
}
