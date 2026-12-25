// N3096 §6.5.8p2,6–7. Only compare positions within one array or one past it.
int relations(int *p, const int *q) {
    return (p < q) + 2 * (p <= q) + 4 * (p > q) + 8 * (p >= q);
}

int main(void) {
    int data[4];
    int *first = data;
    int *last = data + 3;
    int *end = data + 4;
    if (relations(first, last) != 3) return 1;
    if (relations(last, first) != 12) return 2;
    if (relations(last, last) != 10) return 3;
    if (relations(last, end) != 3) return 4;
    if (relations(end, first) != 12) return 5;
    if (relations(end, end) != 10) return 6;
    return 0;
}
