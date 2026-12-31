// N3220 6.3.2.1 and 6.7.4.1. Keep the high bit and distinguish equal low bytes.
// EXIT: 0
int main(void) {
    const volatile unsigned int mask = 0x80000008u;
    if (mask == 8u) return 1;
    if (mask != 0x80000008u) return 2;
    return 0;
}
