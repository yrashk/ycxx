// [expr.ref] and [expr.ass]. The element of a const parameter is read-only.
struct Block { int lane[6]; };
int update(Block);
int update(const Block value) {
    value.lane[5] = 7; //! error
    return 0;
}
