// [lex.key] and [dcl.fct]. The identifier restrict names the callback in C++.
int record(int (*restrict)(int));
int record(int (*)(int));
