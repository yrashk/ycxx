// [dcl.array]. An unscoped enumerator with a negative value cannot supply an array bound.
enum { Negative = -3 };
struct Buffer { int slots[Negative]; }; //! error
