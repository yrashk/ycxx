// N3096 6.3.2.3p3 and 6.5.15. Only the unqualified void cast preserves a null pointer constant.
static int inspect(int *p) {
    const int *empty = (const void *)(5 - 5);
    if (empty != nullptr || (const void *)0 != (void *)0) return 1;
    if ((void *)p == (const void *)0) return 2;
    return (p ? p : (void *)0)[0] != 17;
}

int main(void) {
    int value = 17;
    return inspect(&value);
}
