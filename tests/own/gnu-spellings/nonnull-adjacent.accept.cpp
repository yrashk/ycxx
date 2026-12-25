// [dcl.attr.nodiscard]. Preserve the standard attribute and both GNU groups.
[[nodiscard]] int read_first(int *) __attribute__((nothrow)) __attribute__((nonnull(1)));
int read_second(int *) __attribute__((__nonnull__(1), __nothrow__));
