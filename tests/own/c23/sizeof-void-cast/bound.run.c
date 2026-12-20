// N3096 6.5.17 and 6.6. The fixed bound uses the type without executing the update.
int main(void) {
    int n = 3;
    int data[1 + sizeof((void)++n, (char)0)] = {5, 7};
    if (n != 3 || sizeof data != 2 * sizeof(int)) return 1;
    (void)++n;
    return n != 4 || data[1] != 7;
}
