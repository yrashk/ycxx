// N3220 6.5.18p3 and 6.8.1p3. Only the grouped commas are operators.
static int advance(int *p) {
    p[0] += 1;
    return p[0];
}

static int pack(int first, int last) {
    return first * 10 + last;
}

int main(void) {
    int count[] = {0};
    int a = (advance(count), advance(count)), b = a + 1;
    if (pack((advance(count), a), b) != 23)
        return 1;
    if (count[0] != 3)
        return 2;
    return 0;
}
