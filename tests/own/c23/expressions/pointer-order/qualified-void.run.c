// N3096 §§6.2.5p24, 6.5.8p2, 6.5.9. void is an incomplete object type.
int before(void *p, const void *q) {
    return p < q;
}

int main(void) {
    int data[2];
    void *first = &data[0];
    const void *second = &data[1];
    if (before(first, second) != 1) return 1;
    if (second <= first) return 2;
    if (before(first, first) != 0) return 3;
    if (first != &data[0] || second != &data[1]) return 4;
    return 0;
}
