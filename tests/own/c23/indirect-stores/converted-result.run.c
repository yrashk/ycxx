// N3096 6.3.1.3 and 6.5.16.1. On eight-bit byte targets the result is already reduced modulo 256.
static int store(unsigned char *p, int input) {
    return *p = input;
}

int main(void) {
    unsigned char bytes[] = {7, 9};
    if (store(bytes, -1) != 255)
        return 1;
    if (bytes[0] != 255)
        return 2;
    if (store(bytes + 1, 256) != 0)
        return 3;
    if (bytes[1] != 0)
        return 4;
    return 0;
}
