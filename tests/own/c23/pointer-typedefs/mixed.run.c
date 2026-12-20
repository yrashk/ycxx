// N3096 6.7.6.1 and 6.7.8. The star and its const apply to one name each.
typedef int *const Anchor, Number, *Cursor;

static int read(Cursor p) {
    return *p;
}

int main(void) {
    Number a = 17;
    Number b = 25;
    Anchor fixed = &a;
    Cursor current = fixed;
    current = &b;
    *fixed = *fixed + read(current);
    if (a != 42 || b != 25) return 1;
    return current == fixed;
}
