// [dcl.fct] and GNU attributes. The attributed and plain declarations agree.
int classify(double value) __attribute__((__const__));
int classify(double);
int read_item(const int *value) __attribute__((pure, nonnull(1)));
int read_item(const int *);
