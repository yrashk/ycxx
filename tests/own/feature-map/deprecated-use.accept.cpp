// [dcl.attr.deprecated]: a deprecated declaration remains usable.
[[deprecated("use current()")]] int legacy();
int (*legacy_address())() { return &legacy; }
