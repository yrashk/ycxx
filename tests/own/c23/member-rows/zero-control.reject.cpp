// [dcl.array]. The inner array must have positive extent.
struct Empty {
    int cells[3][0]; //! error
};
