// N3220 6.5.4.4p2 and 6.5.17.1p3. The result has the left operand's type.
static int check(int input) {
    unsigned char byte = 13;
    if (sizeof(byte = input) != 1)
        return 1;
    if (byte != 13)
        return 2;
    return 0;
}

int main(void) {
    return check(5);
}
