int main(void) {
    struct Node a[4] = {};
    a[0].next = a + 1;
    a[1].next = a + 3;
    if (linked(a, a, 3) || !linked(a, a, 2)) return 1;
    if (linked(a, a + 4, -1)) return 2;
    a[1].next = a + 4;
    if (linked(a, a, 4) || !linked(a, a, 3)) return 3;
    if (once(a, 4, a + 4) != 5 || once(a, 2, a + 3) != -3) return 4;
    if (once(a, 0, a) != 1) return 5;
    return local(0) || !local(2) || local(3);
}
