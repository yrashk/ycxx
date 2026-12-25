// N3096 6.2.1 and 6.7.10. The index sees the newly declared complete array.
static int row[2];

int main(void) {
    static int row[4] = {[sizeof row / sizeof row[0] - 1] = 19};
    return row[0] || row[1] || row[2] || row[3] != 19;
}
