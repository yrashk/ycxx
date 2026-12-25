// [dcl.array]. A specified bound must be greater than zero.
struct Table {
    int count;
    void *contexts[0]; //! error
};
