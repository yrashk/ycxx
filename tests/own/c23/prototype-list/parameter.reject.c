// N3096 6.7. Only the last prototype repeats a parameter name in its scope.
int f(int x), g(int x, int x); //! error:28
