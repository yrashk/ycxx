// N3220 6.7.7.2 and 6.7.7.4p14. Only the outer qualifiers of each parameter drop.
typedef const char *(*Lookup)(const int *, long);
int install(Lookup);
int install(const char *(*const volatile lookup)(const int *restrict key, const long n));
