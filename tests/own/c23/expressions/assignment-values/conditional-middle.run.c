// N3220 6.5.16 and 6.5.17.1. The unparenthesized assignment belongs to the middle operand.
static int choose(int flag, int input) {
    int result = flag ? input = 6 : 2;
    return result * 10 + input;
}

int main(void) {
    if (choose(0, 3) != 23)
        return 1;
    if (choose(1, 3) != 66)
        return 2;
    return 0;
}
