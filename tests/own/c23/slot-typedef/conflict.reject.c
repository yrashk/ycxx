// N3096 6.7 and 6.7.8. Pointer and array-of-pointer typedefs are distinct.
typedef int *Slot[1];
typedef int *Slot; //! error:14
