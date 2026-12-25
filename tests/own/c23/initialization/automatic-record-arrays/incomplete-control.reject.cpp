// [dcl.array]. The element type is incomplete.
struct Cell;
int bad() {
    Cell cells[3] = {}; //! error
    return 0;
}
