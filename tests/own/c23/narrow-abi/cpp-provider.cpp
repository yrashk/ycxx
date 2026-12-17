extern "C" short peer_check(bool a, unsigned short b, signed char c, short d,
                           char e, unsigned char f, int g, int h,
                           unsigned char i, short j, bool k, signed char l) {
    if (!a || b != 65535 || c != -17 || d != -24567)
        return 1;
    if (e != 'V' || f != 241 || g != 3 || h != 81)
        return 2;
    if (i != 255 || j != -12345 || !k || l != -101)
        return 3;
    return -30001;
}

extern "C" unsigned char peer_byte(int value) {
    return static_cast<unsigned char>(value);
}

extern "C" signed char peer_signed(short value) {
    return static_cast<signed char>(value);
}

extern "C" unsigned short peer_wide(unsigned char value) {
    return static_cast<unsigned short>(value * 256);
}

extern "C" bool peer_truth(int value) {
    return value != 0;
}

extern "C" char peer_char(char value) {
    return value;
}
