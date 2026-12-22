// The GNU extension permits an omitted argument list or an empty one.
int read_first(int *) __attribute__((nonnull));
int read_second(int *) __attribute__((__nonnull__()));
int read_third(int *) __attribute__((nonnull()));
