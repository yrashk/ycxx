// N3096 6.2.1p7 and 6.7.10p11. Each omitted initializer is followed by a store before use.
int main(void) {
    int first, base = 7, last, offset = base + 2;
    first = offset + 3;
    last = first + base;
    if (first != 12 || last != 19)
        return 1;
    return 0;
}
