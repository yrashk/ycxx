// N3220 6.7.11p12, 6.3.1.3p2 and 6.3.1.1. Eight-bit unsigned char promotes to int.
static int check(int input) {
    unsigned char high = input;
    unsigned char low = high + 1;
    if (high + 1 != 256)
        return 1;
    if (low - high != -255)
        return 2;
    if (low < input)
        return 3;
    return 0;
}

int main(void) {
    return check(-1);
}
