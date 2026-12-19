// N3096 §§6.3.1, 6.6, 6.7.10. Assume 8-bit bytes.
int check(int later) {
    static const unsigned step = 1 ? 3u : 1u / 0u;
    static unsigned char byte = -1;
    static bool active = 256;
    static short seen = {};
    if (later) return byte == 2 && !active && seen == -1;
    if (byte != 255 || !active || seen != 0) return 0;
    byte = byte + step;
    active = false;
    seen = -1;
    return 1;
}

int main(void) {
    if (!check(0)) return 1;
    if (!check(1)) return 2;
    return 0;
}
