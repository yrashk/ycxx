// [dcl.array]. Swapped dimensions describe different types.
typedef int Row[2];
extern int data[2][3];
Row data[3]; //! error
