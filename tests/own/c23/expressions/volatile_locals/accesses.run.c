// N3220 5.1.2.3.3, 6.3.2.1, 6.5.3.5, 6.5.17.2 and 6.7.4.1.
// EXIT: 0
int main(void) {
    volatile int slot = 65539;
    int first = slot;
    slot = -65538;
    int old = slot++;
    int last = slot;
    if (first != 65539) return 1;
    if (old != -65538) return 2;
    if (last != -65537) return 3;
    return 0;
}
