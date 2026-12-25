// [dcl.link] and [dcl.fct]. Check both GNU scanf spellings and compatible repeats.
extern "C" {
typedef __builtin_va_list InputArgs;
int parse(const char *pattern, ...) __attribute__((__format__(__scanf__, 1, 2)));
int parse(const char *, ...);
int parse_args(const char *pattern, InputArgs args)
    __attribute__((format(scanf, 1, 0)));
int parse_args(const char *, InputArgs);
}
