// N3096 6.2.4 and 6.7.10. The two arrays remain distinct after return.
static char *left(void) {
    static char text[] = "ab";
    return text;
}

static char *right(void) {
    static char text[] = {"ab",};
    return text;
}

int main(void) {
    char *a = left();
    char *b = right();
    if (a == b || a[0] != 'a' || b[1] != 'b') return 1;
    a[0] = 'x';
    b[1] = 'y';
    if (left() != a || right() != b) return 2;
    if (a[0] != 'x' || a[1] != 'b' || a[2]) return 3;
    return b[0] != 'a' || b[1] != 'y' || b[2];
}
