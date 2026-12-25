typedef __builtin_va_list elm_args;
extern int elm_read(const char *restrict buffer, const char *restrict pattern,
                    elm_args args)
    __attribute__((__nothrow__, __format__(__scanf__, 2, 0)));
