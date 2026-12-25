// N3220 6.3.1.1-3 and 6.4.4.5. The plain character follows the target's signedness.
static int check(int input) {
    char plain = '\xff';
    signed char low = -127;
    unsigned char high = input;
    if (+plain != '\xff')
        return 1;
    if (low - 1 != -128)
        return 2;
    if (high + 1 != 256)
        return 3;
    plain = 'A';
    low = -1;
    high = plain;
    if (high + low != 'A' - 1)
        return 4;
    return 0;
}

int main(void) {
    return check(-1);
}
