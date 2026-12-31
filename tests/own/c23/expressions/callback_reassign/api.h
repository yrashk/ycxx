typedef int (*Action)(int);
struct Hooks { int marker; Action step; };

int adjust(int);
int use_local(Action fn, const struct Hooks *p, int n);
int use_parameter(Action fn, const struct Hooks *p, int n);
