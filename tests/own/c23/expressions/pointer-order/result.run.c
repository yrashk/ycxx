// N3096 §6.5.8p7. Observe the result type before integer promotion.
int test(int *p, int *q) {
    if (!_Generic(p < q, int: 1, default: 0)) return 1;
    if (!_Generic(p <= q, int: 1, default: 0)) return 2;
    if (!_Generic(p > q, int: 1, default: 0)) return 3;
    if (!_Generic(p >= q, int: 1, default: 0)) return 4;
    return 0;
}

int main(void) {
    int data[2];
    return test(data, data + 1);
}
