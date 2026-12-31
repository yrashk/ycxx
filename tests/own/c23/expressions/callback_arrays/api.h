typedef int (*Action)(int);

int raise_by_five(int);
int lower_by_nine(int);
int fixed(Action fn, int index, int n);
int inferred(Action fn, int index, int n);
