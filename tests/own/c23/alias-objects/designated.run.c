// N3096 6.7.3p10 and 6.7.10. An undesignated element follows the last designator.
typedef unsigned int Weights[5];

static unsigned int read_at(const unsigned int *p, int i) {
    return p[i];
}

int main(void) {
    const Weights values = {[2] = 17, 25, [0] = 9};
    if (values[0] != 9 || values[1] || values[4]) return 1;
    return read_at(values, 2) != 17 || read_at(values, 3) != 25;
}
