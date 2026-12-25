// N3096 6.5.3.4. The array needs no initialized values to supply its size.
int main(void) {
    int a[3];
    static int n = sizeof a / sizeof a[0];
    return n != 3;
}
