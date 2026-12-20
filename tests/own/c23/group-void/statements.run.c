// N3096 6.5.1p6 and 6.8.3. Extra parentheses leave the side effects intact.
static void tick(int *p) {
    ++*p;
}

int main(void) {
    int n = 0;
    (((tick(&n))));
    if (n != 1) return 1;
    (((void)(n += 3)));
    if (n != 4) return 2;
    ((n *= 2, (tick(&n))));
    if (n != 9) return 3;
    ((tick(&n), ((void)++n)));
    return n != 11;
}
