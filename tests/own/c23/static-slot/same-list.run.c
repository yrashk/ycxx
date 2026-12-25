// N3096 6.2.1 and 6.6. Later declarators see the completed local array.
int main(void) {
    static int a[2] = {3, 7}, *p = &a[1], *start = a;
    if (*p != 7 || *start != 3 || p - start != 1) return 1;
    *p = 11;
    return a[1] != 11 || a[0] != 3;
}
