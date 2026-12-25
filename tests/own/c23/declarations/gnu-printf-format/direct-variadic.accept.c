// GNU printf format attribute, three fixed parameters followed by an ellipsis.
typedef __SIZE_TYPE__ BufferExtent;
extern int write_report(char *buffer, BufferExtent size, const char *pattern, ...)
    __attribute__((__format__(__printf__, 3, 4)));
extern int write_report(char *buffer, BufferExtent size, const char *pattern, ...);
extern int report_plain(char *buffer, BufferExtent size, char *pattern, ...)
    __attribute__((format(printf, 3, 4)));
