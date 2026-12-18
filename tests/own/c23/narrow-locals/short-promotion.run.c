// N3220 6.3.1.1, 6.3.1.3 and 6.5.17.1. These targets use 16-bit short and 32-bit int.
static int check(int input) {
    short small = -32767;
    unsigned short large = input;
    if (small - 2 != -32769)
        return 1;
    if (large + 1 != 65536)
        return 2;
    if ((large = large + 2) != 1)
        return 3;
    small = 127;
    if (large - small != -126)
        return 4;
    return 0;
}

int main(void) {
    return check(-1);
}
