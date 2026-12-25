// REQUIRES: linux
// PARITY: #3424
// N3096 6.7.6.3p6,14. Adjust the trailing parameter after resolving the alias.
typedef __builtin_va_list Cursor;
typedef Cursor Queue;
int emit(void *sink, const char *format, Queue values);
int emit(void *, const char *, Cursor);
