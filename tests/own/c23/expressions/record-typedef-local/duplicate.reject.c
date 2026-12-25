// N3220 6.2.1 and 6.7.1. The synonym does not create a new block scope.
typedef struct { int value; } Cell;
typedef Cell Slot;
int keep(int n)
{
    Cell *pending;
    Slot *pending; //! error:11
    return n;
}
