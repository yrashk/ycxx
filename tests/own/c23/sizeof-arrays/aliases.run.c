// N3096 6.2.1, 6.7.7 and 6.7.8. Resolve the element type at each use.
typedef unsigned short Unit;
typedef int Row[3];

int main(void) {
    if (sizeof(Unit[4]) != 4 * sizeof(unsigned short)) return 1;
    if (sizeof(Row[2]) != 6 * sizeof(int)) return 2;
    {
        typedef char Unit;
        if (sizeof(Unit[4]) != 4) return 3;
    }
    return sizeof(Unit[4]) != 4 * sizeof(unsigned short);
}
