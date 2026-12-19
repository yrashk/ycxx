// N3096 6.2.1p7. Each bound sees the outer name until its declarator ends.
typedef const unsigned short Unit;

int main(void) {
    unsigned char count = 41;
    {
        int Unit[sizeof(Unit)] = {5, 7};
        int count[sizeof count + 2] = {1};
        if (sizeof Unit != 2 * sizeof(int)) return 1;
        if (sizeof count != 3 * sizeof(int)) return 2;
        count[2] = Unit[0] + Unit[1];
        if (count[2] != 12) return 3;
    }
    return sizeof(Unit) != 2 || count != 41;
}
