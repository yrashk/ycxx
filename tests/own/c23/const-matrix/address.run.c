// N3096 6.3.2.3 and 6.7.3. Preserve the qualification of the row and its elements.
int main(void) {
    const long rows[2][3] = {{1}, {3, 5, 7}};
    const void *second = &rows[1];
    const long *p = rows[1];
    if (second != p || p[2] != 7) return 1;
    if (&rows[1] - &rows[0] != 1) return 2;
    return sizeof *(&rows[1]) != 3 * sizeof(long);
}
