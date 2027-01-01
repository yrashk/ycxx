// [dcl.decl] and [dcl.array]. The third initializer exceeds the array bound.
// FLAGS: -pedantic-errors
struct Pair { int x; int y; } items[2] = {{1, 2}, {3, 4}, {5, 6}}; //! error
