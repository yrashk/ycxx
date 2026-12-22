// N3220 6.7.1p4 and 6.7.3.4p9. Changing a structure to a union cannot preserve the alias.
typedef struct { int value; } Box;
typedef union { int value; } Box; //! error:30
