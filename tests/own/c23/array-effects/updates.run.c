// N3096 6.7.10. Independent updates distinguish the stored and returned values.
int main(void) {
    int a = 2;
    int b = 4;
    int c = 6;
    int d = 0;
    int row[6] = {a++, ++b, [3] = c += 7, d = 9};
    if (a != 3 || b != 5 || c != 13 || d != 9) return 1;
    if (row[0] != 2 || row[1] != 5 || row[2]) return 2;
    return row[3] != 13 || row[4] != 9 || row[5];
}
