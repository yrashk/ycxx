// [dcl.link]. A C linkage function cannot be overloaded on callback arity.
extern "C" {
typedef int (*Step)(int);
struct Table { int bias; Step step; int tail; };
int install(Table *, Step);
int install(Table *, int (*step)(int, int)); //! error
}
