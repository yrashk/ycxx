static int check(int start, int expected) {
    int result = -1;
    count(start, &result);
    return result != expected || compare(start) != expected;
}

int main(void) {
    if (check(-3, 187) || check(-2, 76)) return 1;
    if (check(4, 23) || check(5, 15)) return 2;
    int out = -1;
    shadow(4, &out);
    if (out != 5) return 3;
    shadow(9, &out);
    return out != 2;
}
