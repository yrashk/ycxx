// N3096 6.7.6.3. Either order fixes the pointer while preserving writable elements.
static void exchange(int a[static const 2], int b[const static 2]) {
    int old = a[1];
    a[1] = b[0];
    b[0] = old;
}

int main(void) {
    int a[2] = {2, 3};
    int b[2] = {5, 7};
    exchange(a, b);
    return a[0] != 2 || a[1] != 5 || b[0] != 3 || b[1] != 7;
}
