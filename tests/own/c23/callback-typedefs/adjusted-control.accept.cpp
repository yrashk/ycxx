// [dcl.fct] and [dcl.typedef]. The first parameter adjusts to a pointer to const int.
typedef int (*Scan)(const int data[4], int length);
typedef int (*Scan)(const int *, int);
