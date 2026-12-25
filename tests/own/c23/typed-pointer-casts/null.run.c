// N3096 6.3.2.3 and 6.5.4. Both casts produce null pointers of the indicated type.
static int empty(const long *p) {
    return p == nullptr;
}

int main(void) {
    long *a = (long *)(6 - 6);
    const long *b = (const long *)nullptr;
    if (a != b || !empty(a)) return 1;
    if (!empty((long *)0)) return 2;
    return (long *)nullptr != (long *)(void *)0;
}
