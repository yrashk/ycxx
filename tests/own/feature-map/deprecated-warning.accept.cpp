// [dcl.attr.deprecated]: exercise the recommended diagnostic on use.
// XFAIL: ycxx accepts the attribute but does not emit the warning (#305)
[[deprecated("use current()")]] int legacy();
int call_legacy() { return legacy(); } //! warning
