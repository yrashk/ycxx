// N3096 6.5.13-14 and 6.5.17. Each evaluated update is sequenced before the next.
static int check(int flag) {
    int n = 4;
    int first = flag && n++;
    int second = flag || --n;
    int last = (n++, ++n, n--);
    return first * 1000 + second * 100 + last * 10 + n;
}

int main(void) {
    if (check(0) != 154)
        return 1;
    if (check(1) != 1176)
        return 2;
    return 0;
}
