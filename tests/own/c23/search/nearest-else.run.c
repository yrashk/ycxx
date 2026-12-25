// N3220 6.8.5.2p2-3 and 6.8.6.2.
static int score(const int *p, int n) {
    int i = 0;
    int result = 0;
    while (i < n) {
        if (p[i] != 0)
            if (p[i] == 1)
                result = result + 5;
            else
                result = result + 2;
        i = i + 1;
    }
    return result;
}

int main(void) {
    int a[] = {2, 0, 1, 3};
    if (score(a, 4) != 9)
        return 1;
    return 0;
}
