// N3096 6.3.2.1 and 6.6. Both names supply the address of the first element.
static int row[3] = {13, 17, 23};
char text[] = "ab";

int main(void) {
    static int *const start = row;
    static const int *view = {row};
    static char *letters = text;
    if (start != row || *view != 13 || *letters != 'a') return 1;
    *start = 31;
    *letters = 'x';
    if (*view != 31 || row[0] != 31 || text[0] != 'x') return 2;
    return row[1] != 17 || text[1] != 'b';
}
