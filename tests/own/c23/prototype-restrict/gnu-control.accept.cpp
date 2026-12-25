// [dcl.fct]. The GNU pointer qualifiers do not distinguish overloads.
int transfer(char *__restrict out, const char *__restrict__ in);
int transfer(char *, const char *);
