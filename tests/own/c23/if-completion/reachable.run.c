// N3096 6.8.6.3. A break and a single-arm if both leave reachable work.
static int compute(int mode, int x) {
    switch (mode) {
    case 1:
        if (x < 0) return -1;
        else break;
    default:
        return 3;
    }
    if (x == 0) return 7;
    return x + 11;
}

int main(void) {
    if (compute(1, -2) != -1 || compute(0, 2) != 3) return 1;
    return compute(1, 0) != 7 || compute(1, 2) != 13;
}
