// N3220 6.3.1.1 and 6.8.5.3p5. The targets have eight-bit unsigned char.
static int choose(int input) {
    unsigned char byte = input;
    switch (byte) {
    case 255:
        return 5;
    case 0:
        return 8;
    default:
        return 1;
    }
    return 0;
}

int main(void) {
    if (choose(-1) != 5)
        return 1;
    if (choose(256) != 8)
        return 2;
    return 0;
}
