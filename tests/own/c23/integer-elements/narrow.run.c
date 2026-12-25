// N3220 6.3.1.3, 6.5.3.2 and 6.5.7. The native targets have 16-bit short.
static int change(signed char *bytes, short *offsets, unsigned short *codes, int i) {
    int before = bytes[i] + offsets[i];
    bytes[i] = -7;
    *(offsets + i) = -1000;
    codes[i] = before;
    return before;
}

int main(void) {
    signed char bytes[] = {2, -3, 5};
    short offsets[] = {10, -300, 30};
    unsigned short codes[3] = {-1, 1};
    if (sizeof bytes != 3 || sizeof offsets != 6 || sizeof codes != 6)
        return 1;
    if (change(bytes, offsets, codes, 1) != -303)
        return 2;
    if (bytes[1] != -7 || offsets[1] != -1000 || codes[1] != 65233)
        return 3;
    if (bytes[0] != 2 || offsets[0] != 10 || codes[0] != 65535)
        return 4;
    if (bytes[2] != 5 || offsets[2] != 30 || codes[2] != 0)
        return 5;
    return 0;
}
