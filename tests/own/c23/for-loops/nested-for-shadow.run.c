// N3220 6.2.1p4, 6.8.6.4p1 and 6.5.3.5p2.
int main(void) {
    int i = 12;
    int total = 0;
    for (int i = 1; i < 4; ++i) {
        for (int i = 2; i > 0; i--)
            total = total + i;
        total = total + i;
    }
    if (total != 15)
        return 1;
    if (i != 12)
        return 2;
    for (int i = 0; i < 2; i = i + 1)
        total = total + i;
    if (total != 16)
        return 3;
    if (i != 12)
        return 4;
    return 0;
}
