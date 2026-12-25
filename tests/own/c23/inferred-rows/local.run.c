// N3096 6.7.10. Each braced row contributes one outer element.
int main(void) {
    int a[][2] = {{1, 2}, {3, 4}};
    if (sizeof a != 2 * sizeof a[0]) return 1;
    a[0][1] += a[1][0];
    return a[0][1] != 5 || a[1][1] != 4;
}
