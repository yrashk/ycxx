// N3220 6.3.2.1, 6.5.4.4 and 6.5.5. Unary plus promotes the narrow operand.
static int check(int input) {
    const short delta = (short)input;
    const unsigned short wide = (unsigned short)delta;
    const unsigned char byte = (unsigned char)wide;
    const signed char sign = (signed char)delta;
    const bool flag = (_Bool)input;
    if (sizeof delta != sizeof(short))
        return 1;
    if (sizeof +wide != sizeof(int))
        return 2;
    if (sizeof byte != 1)
        return 3;
    if (sizeof true != sizeof(_Bool))
        return 4;
    if (sizeof +false != sizeof(int))
        return 5;
    if (byte + sign + flag != 255)
        return 6;
    return 0;
}

int main(void) {
    return check(-1);
}
