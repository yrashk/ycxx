// [dcl.link]. The C linkage declarations must have compatible parameter types.
struct Origin { int *slot; unsigned int mask; };
struct Replica { int *slot; unsigned int mask; };
extern "C" int inspect(Origin);
extern "C" int inspect(Replica value) { return 0; } //! error:16
