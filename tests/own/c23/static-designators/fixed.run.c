// N3096 6.7.10. Unspecified elements of a static array start at zero.
static int row[3] = {[1] = 42};

int main(void) {
    if (row[0] || row[1] != 42 || row[2]) return 1;
    row[0] = row[1] + 1;
    return row[0] != 43;
}
