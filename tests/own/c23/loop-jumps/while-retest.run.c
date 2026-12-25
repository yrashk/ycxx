// N3220 6.8.6.2 and 6.8.7.3.
int main(void) {
    int i = 0;
    int total = 0;
    while (i < 3) {
        ++i;
        if (i > 3)
            return 1;
        if (i == 3)
            continue;
        total += i;
    }
    if (total != 3)
        return 2;
    return 0;
}
