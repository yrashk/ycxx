// [dcl.type.elab]. A class is not an enumeration.
struct Mode { int value; };
int state(enum Mode value) { return 0; } //! error
