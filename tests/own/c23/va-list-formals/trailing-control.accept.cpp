// [dcl.link] and [dcl.fct]. The compiler-provided type follows the target ABI.
extern "C" {
typedef __builtin_va_list Cursor;
typedef Cursor Queue;
int emit(void *sink, const char *format, Queue values);
int emit(void *, const char *, Cursor);
}
