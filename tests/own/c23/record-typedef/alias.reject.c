// N3096 6.7 and 6.7.8. A scalar typedef cannot be redeclared for a structure.
typedef long Length;
typedef struct { int units; } Length; //! error
