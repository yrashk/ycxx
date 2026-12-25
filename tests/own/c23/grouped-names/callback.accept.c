// N3220 6.7.7.1p6 and 6.7.7.4p14. Only the inner group declares a function pointer.
typedef int (*Visitor)(const char *, void *);
int walk(Visitor, void *);
int (walk)(int (*visit)(const char *name, void *data), void *context);
