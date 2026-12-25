// N3220 6.8.6.4p1-2, 6.5.3.5p2 and 6.5.4.1.
int main(void) {
    int i = 8;
    int total = 0;
    for (i = 1; i < 4; i++)
        total = total + i;
    for (; i > 1; --i)
        total = total + i;
    if (total != 15)
        return 1;
    if (i != 1)
        return 2;
    for (i = 5; i < 3; ++i)
        total = 0;
    if (i != 5)
        return 3;
    if (total != 15)
        return 4;
    return 0;
}
