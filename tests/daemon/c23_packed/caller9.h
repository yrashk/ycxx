int main(void) {
    struct First first = {};
    struct Last last = {};
    first.a[0] = -333;
    last.a[0] = -351;
    last.a[1] = 357;
    last.a[2] = -367;
    return after9(121, -122, 123, -124, 125, -126, 127, -128, 129,
                  first, 339, last, 369);
}
