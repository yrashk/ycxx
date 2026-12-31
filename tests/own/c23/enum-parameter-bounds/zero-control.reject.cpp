// [dcl.array]. The bound must be greater than zero.
// FLAGS: -pedantic-errors
enum { Width = 2 };
int scan(int values[Width - 2]); //! error
