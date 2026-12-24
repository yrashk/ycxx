// [basic.scope.block]. Repeating a local name through a synonym is still a redeclaration.
typedef struct { int value; } Cell;
typedef Cell Slot;
int keep(int n)
{
    Cell *pending;
    Slot *pending; //! error
    return n;
}
