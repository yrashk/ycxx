// N3096 §§6.5.16p3, 6.5.16.2p4. Check the value and the store separately.
int main(void) {
    int x = 7;
    if ((x *= -5) != -35 || x != -35) return 1;
    if ((x /= 4) != -8 || x != -8) return 2;
    if ((x %= 3) != -2 || x != -2) return 3;
    if ((x += 15) != 13 || x != 13) return 4;
    if ((x -= 8) != 5 || x != 5) return 5;
    if ((x <<= 3) != 40 || x != 40) return 6;
    if ((x >>= 2) != 10 || x != 10) return 7;
    if ((x &= 6) != 2 || x != 2) return 8;
    if ((x ^= 7) != 5 || x != 5) return 9;
    if ((x |= 3) != 7 || x != 7) return 10;

    // The shift uses the promoted left type even with a wider count.
    unsigned u = 0x80000000u;
    if ((u >>= 4LL) != 0x08000000u || u != 0x08000000u) return 11;

    // Usual arithmetic conversions apply before division (32-bit int).
    int y = -2;
    if ((y /= 2u) != 2147483647 || y != 2147483647) return 12;
    return 0;
}
