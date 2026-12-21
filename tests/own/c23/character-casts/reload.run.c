// N3096 6.2.6.1 and 6.5. The all-zero representation is integer zero.
static int clear(int *p) {
    signed char *bytes = (signed char *)p;
    for (unsigned int i = 0; i < sizeof *p; ++i) bytes[i] = 0;
    return *p;
}

int main(void) {
    int value = 123;
    if (clear(&value) != 0) return 1;
    return value != 0;
}
