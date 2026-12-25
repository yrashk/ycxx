// N3220 4p6 and 6.7.7.4p14. GNU attributes preserve ordinary qualifiers and types.
int classify(double value) __attribute__((__const));
int classify(double);
int scale(const int value) __attribute__((const(), nothrow));
int scale(int);
int read_item(const int *value) __attribute__((pure(), nonnull(1)));
int read_item(const int *);
