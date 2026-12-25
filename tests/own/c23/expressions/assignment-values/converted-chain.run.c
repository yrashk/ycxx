// N3220 6.3.1.3p2 and 6.5.17.1-2. Each assignment propagates its converted value.
static int check(int source, int target) {
    unsigned int wide = 0;
    unsigned char byte = 0;
    int result = target = byte = wide = source;
    if (wide != 0u - 1u)
        return 1;
    if (byte != 255)
        return 2;
    if (target != 255)
        return 3;
    if (result != 255)
        return 4;
    return 0;
}

int main(void) {
    return check(-1, 0);
}
