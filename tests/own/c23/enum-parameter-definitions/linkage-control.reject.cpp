// [dcl.link]. C linkage excludes an overload for the integer parameter.
enum First { Low = -3 };
extern "C" int trace(enum First);
extern "C" int trace(int n) { return n; } //! error
