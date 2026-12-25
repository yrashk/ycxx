// N3096 6.5.1.1p4 and 6.5.3.2p1. Address formation requires the selected lvalue.
int main(void) {
    int first = 3;
    int second = 7;
    int *selected = &_Generic(1u, int: first, unsigned int: second);
    selected[0] = 17;
    if (first != 3)
        return 1;
    if (second != 17)
        return 2;
    return 0;
}
