// N3220 6.8.2p4 and 6.8.5.3p4-5. Default falls through to the stacked labels.
static int score(int x) {
    int n = 0;
    switch (x) {
    case -3:
        n = 1;
        break;
    default:
        n = 4;
    case 2:
    case 7:
        n += 3;
        break;
    case 9:
        n = 8;
    }
    return n;
}

int main(void) {
    if (score(-3) != 1)
        return 1;
    if (score(2) != 3)
        return 2;
    if (score(7) != 3)
        return 3;
    if (score(0) != 7)
        return 4;
    if (score(9) != 8)
        return 5;
    return 0;
}
