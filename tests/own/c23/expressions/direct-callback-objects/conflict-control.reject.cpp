// [basic.scope.scope]. Both declarations name the same variable.
using Operation = int (*)(int);
extern Operation callback;
int (*callback)(int, int); //! error
