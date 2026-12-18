// N3220 6.5.14-15 and 6.5.17.1. Only one of the two right operands executes.
static int select_value(int flag) {
    int value = 5;
    int first = flag && (value = 7);
    int second = flag || (value = 9);
    return first * 100 + second * 10 + value;
}

int main(void) {
    if (select_value(0) != 19)
        return 1;
    if (select_value(1) != 117)
        return 2;
    return 0;
}
