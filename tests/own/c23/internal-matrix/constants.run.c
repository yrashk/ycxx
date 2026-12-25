// N3096 6.6 and 6.7.10. Each expression initializes one const element.
static const short weights[3][2] = {{-2, 3 * 5}, {}, {1 << 2, 9}};

static int read_row(const short row[2]) {
    return row[0] + row[1];
}

int main(void) {
    if (weights[0][0] != -2 || weights[0][1] != 15) return 1;
    if (weights[1][0] || weights[1][1]) return 2;
    return read_row(weights[2]) != 13;
}
