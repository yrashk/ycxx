// [dcl.decl] and [dcl.array]. Two declarators define the same object.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } item = {11, 13}, item = {17, 19}; //! error
