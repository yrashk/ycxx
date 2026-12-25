// N3096 6.7.3 and 6.7.8. A const pointer alias still allows element writes.
typedef int (*View)[3];
int cells[2][3] = {{1}, {2, 3, 4}};
const View fixed = cells;

int main(void) {
    extern int (*const fixed)[3];
    fixed[0][2] = fixed[1][1];
    return cells[0][2] != 3 || cells[1][2] != 4;
}
