// N3220 6.3.1.3 and 6.5.5-8. The targets use 8-bit bytes and 16-bit short.
static int check(int n) {
    if ((unsigned char)n + 1 != 256)
        return 1;
    if ((unsigned char)(n + 1) != 0)
        return 2;
    if ((unsigned short)n != 65535)
        return 3;
    if ((unsigned long)n != ~0UL)
        return 4;
    if ((unsigned long long)n != ~0ULL)
        return 5;
    return 0;
}

int main(void) {
    if ((unsigned long long)1u << 63 != 0x8000000000000000ULL)
        return 6;
    if ((bool)0x8000000000000000ULL != 1)
        return 7;
    return check(-1);
}
