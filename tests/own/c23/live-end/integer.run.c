// N3096 6.9.1p12. The caller discards the result when execution reaches the end.
static int update(int *p, int stop) {
    *p += 3;
    if (stop) return *p;
    *p *= 2;
}

int main(void) {
    int value = 1;
    update(&value, 0);
    if (value != 8) return 1;
    return update(&value, 1) != 11;
}
