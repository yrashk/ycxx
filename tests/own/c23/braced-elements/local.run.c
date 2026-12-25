// N3096 6.2.4 and 6.7.10. Empty elements take up slots and initialize once.
static int step(void) {
    static int data[] = {{2 * 3}, {}, [3] = {11,}, {}};
    if (sizeof data != 5 * sizeof(int)) return -1;
    if (data[0] != 6 || data[2] || data[3] != 11 || data[4]) return -2;
    return data[1]++;
}

int main(void) {
    if (step() != 0) return 1;
    return step() != 1;
}
