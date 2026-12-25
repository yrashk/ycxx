// N3096 §§6.5.6, 6.5.16.2. Offsets count elements, including a negative step.
int main(void) {
    int values[6];
    int *p = values;
    int *q = p += 5;
    if (q != &values[5] || p != q) return 1;
    q = p -= 3;
    if (q != &values[2] || p != q) return 2;
    q = p += -1;
    if (q != &values[1] || p != q) return 3;
    return 0;
}
