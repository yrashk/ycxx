// N3096 6.2.1p7. The typedef is unavailable at this point of use.
enum { Offset = (Count) + 2 }; //! error:18
typedef unsigned int Count;
