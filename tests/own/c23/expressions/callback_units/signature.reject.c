// N3096 6.7p4 and 6.7.6.3p14. The declarations share a scope and disagree on arity.
typedef int (*Step)(int);
struct Table { int bias; Step step; int tail; };
int install(struct Table *, Step);
int install(struct Table *, int (*step)(int, int));
//! error@5:5
