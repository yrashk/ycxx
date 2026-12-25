// N3220 6.5.17.1 and 6.5.18. The comma sequences the two updates to the parameter.
static int check(int value) {
    int saved = 0;
    int result = (saved = value = 4, value = saved + 7);
    if (saved != 4)
        return 1;
    if (value != 11)
        return 2;
    if (result != 11)
        return 3;
    return 0;
}

int main(void) {
    return check(9);
}
