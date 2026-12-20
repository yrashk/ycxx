// N3096 6.7.3 and 6.7.10. Qualification applies to the elements.
typedef int Table[3];

static int read_at(const int *p, int i) {
    return p[i];
}

int main(void) {
    static const Table weights = {2 * 7, -5};
    static Table scratch = {1};
    scratch[1] = read_at(weights, 0);
    if (scratch[0] != 1 || scratch[1] != 14 || scratch[2]) return 1;
    return weights[1] != -5 || weights[2] != 0;
}
