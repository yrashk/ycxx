// N3220 6.3.1.2, 6.4.4.6 and 6.5.17.1. Test the entire source value for zero.
static int check(int input) {
    bool flag = input;
    _Bool other = false;
    if (flag != true)
        return 1;
    if ((other = input) != 1)
        return 2;
    if (other + flag != 2)
        return 3;
    flag = input - input;
    if (flag != false)
        return 4;
    return 0;
}

int main(void) {
    if (check(256) != 0)
        return 1;
    if (check(-65536) != 0)
        return 2;
    bool high = 0x100000000ULL;
    if (!high)
        return 3;
    return 0;
}
