int main(void) {
    if (replay() != 0 || calls != 4) return 1;
    if (replay() != 0 || calls != 8) return 2;
    struct Meter m = {17, add, 40};
    if (forward(&m) != 41 || calls != 9) return 3;
    if (m.step != subtract || m.total != 41 || m.guard != 17) return 4;
    return 0;
}
