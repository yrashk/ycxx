// Included separately in the C and C++ translation units.
int *COUNTER(void) {
    static int value = 8;
    return &value;
}
