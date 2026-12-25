// N3096 6.7.10 and 6.9.2. Tentative and empty definitions start at zero.
unsigned short cells[2][3];
extern unsigned short cells[2][3];
const int zeros[3][2] = {};

int main(void) {
    if (cells[1][2] || zeros[2][1]) return 1;
    cells[1][2] = 17;
    return cells[0][2] || cells[1][2] != 17;
}
