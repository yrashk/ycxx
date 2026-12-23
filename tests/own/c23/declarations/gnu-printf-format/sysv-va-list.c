// x86-64 SysV header-free prototype with a final va_list parameter.
typedef __SIZE_TYPE__ OutputCount;
typedef __builtin_va_list ArgumentFeed;

extern int write_report_args(char *buffer, OutputCount size, const char *pattern,
                             ArgumentFeed arguments)
    __attribute__((format(printf, 3, 0)));
extern int write_report_args(char *buffer, OutputCount size, const char *pattern,
                             ArgumentFeed arguments);
