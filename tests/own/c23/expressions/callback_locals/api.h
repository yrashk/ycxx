typedef int (*Action)(int);

int adjust(int);
int from_function(int n);
int from_copy(Action fn, int n);
int shadow(Action fn, int n);
