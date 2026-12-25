extern "C" {
extern unsigned int masks[5];
extern int offsets[3];
}

int main() {
    // Force actual reloads of an explicit element and the zero-filled tail.
    volatile unsigned int *bits = masks;
    volatile int *delta = offsets;
    if (bits[0] != 4294967295U || bits[1] != 2 || bits[2] != 4294967293U) return 1;
    if (bits[3] || bits[4]) return 2;
    if (delta[0] != -17 || delta[1] || delta[2] != 25) return 3;
    bits[4] = 11;
    delta[0] = -9;
    if (bits[4] != 11 || delta[0] != -9) return 4;
    return bits[3] != 0 || delta[1] != 0;
}
