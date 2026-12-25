// N3096 6.7.10. Closing the designated row resumes at the next row.
int main(void) {
    int a[3][2] = {[1] = {[1] = 4}, {6}};
    if (a[0][0] || a[0][1] || a[1][0] || a[1][1] != 4) return 1;
    return a[2][0] != 6 || a[2][1];
}
