// N3096 6.3.2.3 and 6.5.4. The void pointer carries the address of a pointer object.
int main(void) {
    int value = 7;
    int *p = &value;
    int **q = &p;
    void *opaque = (void *)q;
    int **restored = (int **)opaque;
    if (restored != q || *restored != p) return 1;
    **restored = 41;
    int **implicit = opaque;
    *implicit = nullptr;
    return value != 41 || p != nullptr;
}
