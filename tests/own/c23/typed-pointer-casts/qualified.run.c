// N3096 6.3.2.3 and 6.5.4. The original object is writable through each restored pointer.
int main(void) {
    unsigned int value = 11;
    const unsigned int *view = (const unsigned int *)&value;
    unsigned int *p = (unsigned int *)view;
    *p = 17;
    if (*view != 17) return 1;
    const void *opaque = view;
    unsigned int *q = (unsigned int *)opaque;
    *q = 29;
    return p != q || value != 29;
}
