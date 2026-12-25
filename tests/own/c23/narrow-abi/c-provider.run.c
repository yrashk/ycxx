// N3096 6.5.2.2p4-5 and 6.8.6.4p3. The last four arguments follow eight integer slots.
// PEER: cpp-caller.cpp
unsigned short c_pack(signed char a, unsigned char b, short c, unsigned short d,
                      bool e, char f, int g, int h,
                      signed char i, unsigned short j, bool k, unsigned char l) {
    if (a != -91 || b != 237 || c != -23123 || d != 59123)
        return 1;
    if (!e || f != 'Q' || g != 17 || h != -42)
        return 2;
    if (i != -73 || j != 61234 || k || l != 251)
        return 3;
    return j + l;
}

signed char c_signed(short value) {
    return value;
}

unsigned char c_byte(int value) {
    return value;
}

short c_short(signed char value) {
    return value * 200;
}

_Bool c_truth(int value) {
    return value;
}

char c_char(char value) {
    return value;
}
