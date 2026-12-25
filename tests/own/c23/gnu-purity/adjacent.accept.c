// N3220 4p6 and 6.10.5. The GNU pure attribute sits between two other suffixes.
#define READ_ONLY __attribute__((__pure__))
int compare(const void *, const void *, unsigned long)
    __attribute__((__nothrow__)) READ_ONLY __attribute__((__nonnull__(1, 2)));
int compare(const void *left, const void *right, unsigned long length);
