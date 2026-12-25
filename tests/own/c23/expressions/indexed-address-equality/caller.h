int main(void) {
    struct Node a[4] = {};
    a[0].next = a + 1;
    a[1].next = a + 3;
    if (linked(a, a, 3) || !linked(a, a, 2)) return 1;
    if (linked(a, a + 3, 0) || !linked(a, a + 3, -1)) return 2;
    if (once(a, 3, a + 3) != 4 || once(a, 2, a + 3) != -3) return 3;
    if (once(a, 0, a) != 1) return 4;
#ifdef C_PROVIDER
    // In C, & cancels the implied indirection of the subscript.
    a[1].next = a + 4;
    if (linked(a, a, 4) || !linked(a, a, 3)) return 5;
    if (!linked(a, a + 4, -1)) return 6;
    if (once(a, 4, a + 4) != 5 || local(3)) return 7;
    if (next_index(a, 1, a + 2) != 2 || next_index(a, 0, a) != -1) return 8;
#endif
    return local(0) || !local(2);
}
