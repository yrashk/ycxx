// N3220 4p6 and 6.7.7.1p6. The GNU suffix ends before the next declaration.
extern int (count)(const int *items) __attribute__((__nothrow__, __nonnull__(1)));
extern int (limit)(void);
int count(const int *);
int limit(void);
