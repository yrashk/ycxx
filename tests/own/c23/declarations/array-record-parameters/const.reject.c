// N3096 6.5.2.3 and 6.5.16. A const parameter gives read-only array elements.
struct Block { int lane[6]; };
int update(struct Block);
int update(const struct Block value) {
    value.lane[5] = 7; //! error
    return 0;
}
