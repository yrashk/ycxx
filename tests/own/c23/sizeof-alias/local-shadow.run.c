// N3220 6.2.1p4,7 and 6.5.4.4. Leaving the inner block restores the typedef name.
typedef signed char Cell;

int main(void) {
    if (sizeof(Cell) != 1)
        return 1;
    {
        int Cell = 7;
        if (sizeof(Cell) != sizeof(int))
            return 2;
    }
    if (sizeof(Cell) != 1)
        return 3;
    return 0;
}
