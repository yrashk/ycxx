// N3096 6.5.3.2 and 6.5.3.4. Suppress the first index and evaluate the next once.
int main(void) {
    int rows[2][3] = {{3, 4}, {5, 6}};
    int i = 0;
    if (sizeof *(&rows[i++]) != 3 * sizeof(int) || i != 0) return 1;
    if (&(rows[i++]) != rows || i != 1) return 2;
    return (*(&rows[i++]))[1] != 6 || i != 2;
}
