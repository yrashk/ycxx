// N3220 6.7.1p4 and 6.7.9p3. Both spellings denote the same function type.
typedef int Inspect(const char *text, int index);
typedef Inspect Examine;
typedef int Examine(const char *, int);
typedef Examine Inspect;
