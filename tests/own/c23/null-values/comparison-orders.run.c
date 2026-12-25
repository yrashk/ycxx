// N3220 6.3.2.3p3-4 and 6.5.10p2-6. Each operand order sees both pointer states.
static int classify(const int *p) {
    return (p == nullptr) + 2 * (nullptr != p) + 4 * (0x0UL == p) + 8 * (p != 0);
}

int main(void) {
    int data[] = {17};
    if (classify(nullptr) != 5)
        return 1;
    if (classify(0x0UL) != 5)
        return 2;
    if (classify(data) != 10)
        return 3;
    return 0;
}
