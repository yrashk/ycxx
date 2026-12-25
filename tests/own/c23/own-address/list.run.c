// N3096 6.7.10. Initializers see their own objects and earlier declarators.
static int choose(int *p, int *q) {
    if (p == q) return 0;
    return *p + 2;
}

int main(void) {
    int a = 4, b = choose(&a, &b), c = choose(&b, &c);
    return b != 6 || c != 8;
}
