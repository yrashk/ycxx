// N3096 6.7.10p2,11. Empty initialization supplies a value for every object.
int main(void) {
    int value = {};
    int *p = {};
    int cells[3] = {};
    if (value != 0 || p != nullptr)
        return 1;
    if (cells[0] != 0 || cells[1] != 0 || cells[2] != 0)
        return 2;
    return 0;
}
