// N3096 6.5.2.4 and 6.5.3.1. Observe each result separately from the stored value.
static int check(int n) {
    int old = n++;
    if (old != -2 || n != -1)
        return 1;
    if (++n != 0 || n != 0)
        return 2;
    if (n-- != 0 || n != -1)
        return 3;
    if (--n != -2 || n != -2)
        return 4;
    return 0;
}

int main(void) {
    return check(-2);
}
