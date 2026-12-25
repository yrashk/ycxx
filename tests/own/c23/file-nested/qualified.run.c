// N3096 6.3.2.3 and 6.7.6.3. The middle pointer is const through the returned view.
static int value = 5;
static int *slot = &value;
static int *const *const fixed = &slot;

int *const *view(void) {
    return &slot;
}

int main(void) {
    int *const *p = view();
    if (p != fixed || *p != &value) return 1;
    **p = 19;
    return value != 19 || **fixed != 19;
}
