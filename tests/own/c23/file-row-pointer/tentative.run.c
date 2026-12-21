// N3096 6.9.2. A tentative pointer definition starts as a null pointer.
extern int (*current)[2];
int (*current)[2];
int (*current)[2];
int cells[2][2];

int main(void) {
    if (current != nullptr) return 1;
    current = cells;
    current[1][1] = 9;
    return cells[1][1] != 9 || cells[0][1];
}
