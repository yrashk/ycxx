// N3096 6.7.10. A braced pointer initializer uses the ordinary conversions.
int main(void) {
    int value = 7;
    int *p = {&value,};
    const int *view = {p};
    int *missing = {4 - 4};
    int *empty = {};
    if (missing || empty || *view != 7) return 1;
    *p = 23;
    return *view != 23;
}
