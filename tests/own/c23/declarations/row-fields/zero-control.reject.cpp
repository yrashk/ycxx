// [dcl.array]. The pointed-to array must have a positive bound.
// FLAGS: -pedantic-errors
struct Grid {
    int (*row)[0]; //! error
};
