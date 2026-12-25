// [dcl.array]. The bound must be positive.
struct Row {
    int count;
    int items[7 - 7]; //! error
};
