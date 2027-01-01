typedef int (*Action)(int);

int increment(int);
int reflect(int);
int direct(int n);
int replace(Action fn, int n);
int shadow(Action fn, int n);
