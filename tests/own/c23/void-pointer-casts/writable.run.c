// N3096 6.3.2.3 and 6.5.4. The underlying object is writable.
static void *expose(const int *p) {
    return (void *)p;
}

int main(void) {
    int value = 7;
    const int *view = &value;
    int *restored = expose(view);
    if (restored != &value) return 1;
    *restored = 13;
    return *view != 13;
}
