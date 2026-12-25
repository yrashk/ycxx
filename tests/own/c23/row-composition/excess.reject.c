// N3096 6.7.10. A braced initializer cannot exceed the aliased width.
// FLAGS: -pedantic-errors
typedef int Row[2];
Row data[3] = {{1, 2, 3}, {4}}; //! error
