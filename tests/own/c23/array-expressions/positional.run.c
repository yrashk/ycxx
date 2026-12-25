// N3096 6.2.1 and 6.7.10. Every call takes a fresh copy of the local values.
static int check(int x) {
    int offset = x + 2;
    const int data[] = {x, offset, x * offset};
    int tail[4] = {offset - x, x};
    offset = 0;
    if (sizeof data != 3 * sizeof(int)) return 1;
    if (data[0] != x || data[1] != x + 2 || data[2] != x * (x + 2)) return 2;
    if (tail[0] != 2 || tail[1] != x) return 3;
    return tail[2] != 0 || tail[3] != 0;
}

int main(void) {
    if (check(-5)) return 1;
    return check(7);
}
