typedef const char PatternChar;
extern int announce_text(int mode, int channel, PatternChar *text, ...)
    __attribute__((format(printf, 3, 4)));
extern int announce_qualified(int mode, int channel, const char *const text, ...)
    __attribute__((__format__(printf, 3, 4)));
