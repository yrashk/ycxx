// [dcl.fct]. An omitted bound also yields a pointer to const int in C++.
int inspect(int n, const int values[]);
int inspect(int, const int *);
