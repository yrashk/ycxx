// N3096 6.8.4.1 and 6.8.6.4. Either selection returns directly.
int sign(int x) {
    if (x < 0) return -1;
    else return 1;
}

int main(void) {
    if (sign(-7) != -1) return 1;
    if (sign(0) != 1) return 2;
    return sign(9) != 1;
}
