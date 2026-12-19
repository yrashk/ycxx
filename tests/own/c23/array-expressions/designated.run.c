// N3096 6.7.10. Only the indices require constants. The largest index fixes the bound.
static int check(int value) {
    int step = value + 3;
    int data[] = {[3] = value, step, [0] = step - value, [3] = value + 1};
    if (sizeof data != 5 * sizeof(int)) return 1;
    if (data[0] != 3 || data[1] || data[2]) return 2;
    return data[3] != value + 1 || data[4] != step;
}

int main(void) {
    if (check(8)) return 1;
    return check(-4);
}
