// N3096 6.8.5.1. Both supplied arguments reach an explicit return.
static int count_up(int n) {
    while (1) {
        if (n == 3) return n;
        ++n;
    }
}

int main(void) {
    if (count_up(0) != 3) return 1;
    return count_up(3) != 3;
}
