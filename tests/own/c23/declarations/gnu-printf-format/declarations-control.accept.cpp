// [dcl.link] and [dcl.fct]. GNU format attributes leave the signature unchanged.
extern "C" {
typedef __builtin_va_list OutputArgs;
int render(int channel, const char *pattern, ...) __attribute__((format(printf, 2, 3)));
int render(int, const char *, ...);
int render_args(int channel, const char *pattern, OutputArgs args)
    __attribute__((__format__(__printf__, 2, 0)));
int render_args(int, const char *, OutputArgs);
}
