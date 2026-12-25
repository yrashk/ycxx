// N3096 6.7. A typedef name cannot also name an object in this scope.
typedef int Index;
extern int *Index[2]; //! error:13
