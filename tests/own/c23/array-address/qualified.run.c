// N3096 6.3.2.3 and 6.7.3. Conversion to void preserves the address.
int main(void) {
    int a[2] = {};
    const int b[3] = {};
    void *p = &a;
    const void *q = &b;
    return p != &a[0] || q != &b[0];
}
